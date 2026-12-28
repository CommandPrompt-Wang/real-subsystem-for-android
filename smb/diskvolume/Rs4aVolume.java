// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

import java.io.*;
import java.lang.reflect.Method;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.*;

public final class Rs4aVolume {
    private static BufferedReader reader(InputStream stream) {
        return new BufferedReader(new InputStreamReader(stream, StandardCharsets.UTF_8));
    }

    private static boolean findVolume(String id, String uuid, boolean requireMounted) throws Exception {
        Process list = new ProcessBuilder("sm", "list-volumes", "stub").start();
        boolean found = false;
        try (BufferedReader lines = reader(list.getInputStream())) {
            String line;
            while ((line = lines.readLine()) != null) {
                String[] fields = line.trim().split("\\s+");
                if (fields.length == 3 && fields[0].equals(id) && fields[2].equals(uuid)
                        && (!requireMounted || fields[1].equals("mounted"))) found = true;
            }
        }
        if (list.waitFor() != 0) throw new IOException("Cannot list stub volumes");
        return found;
    }

    private static boolean documentRootReady(String uuid) throws Exception {
        String uri = "content://com.android.externalstorage.documents/document/" + uuid + "%3A";
        Process query = new ProcessBuilder("content", "query", "--uri", uri,
                "--projection", "document_id").redirectErrorStream(true).start();
        boolean found = false;
        try (BufferedReader lines = reader(query.getInputStream())) {
            String line;
            while ((line = lines.readLine()) != null) {
                if (line.endsWith(" document_id=" + uuid + ":")) found = true;
            }
        }
        return query.waitFor() == 0 && found;
    }

    public static void main(String[] args) {
        try {
            run(args);
        } catch (Exception failure) {
            failure.printStackTrace(System.err);
            System.exit(1);
        }
    }

    private static void run(String[] args) throws Exception {
        boolean reset = args.length == 1 && args[0].equals("--reset");
        boolean forceCleanup = args.length == 1 && args[0].equals("--force-cleanup");
        boolean maintenance = reset || forceCleanup;
        boolean clean = args.length == 3 && (args[2].equals("--clean-empty") || args[2].equals("--clean-all"));
        if (!maintenance && args.length != 2 && !clean)
            throw new IllegalArgumentException("Expected diskclient and abstract socket, optional cleanup, --reset or --force-cleanup");
        try (Rs4aVolumeState state = new Rs4aVolumeState(new File("/data/local/rs4a"))) {
            state.checkNoExistingClient();
            if (maintenance) {
                if (reset) {
                    state.reset();
                    System.out.println("RESET");
                } else {
                    state.forceRecover();
                    System.out.println("CLEANED");
                }
                return;
            }
            String uuid = state.uuid();
            if (clean) state.cleanMount(args[2].equals("--clean-empty"));
            state.recover(uuid);
            mount(args, uuid, state);
        }
    }

    // Android 10 exposes five arguments; newer vold versions add disk flags.
    static Method stubVolumeCreator(Class<?> api) throws NoSuchMethodException {
        try {
            return api.getMethod("createStubVolume", String.class, String.class, String.class,
                    String.class, String.class, int.class);
        } catch (NoSuchMethodException legacy) {
            return api.getMethod("createStubVolume", String.class, String.class, String.class,
                    String.class, String.class);
        }
    }

    static String createStubVolume(Method create, Object vold, String path, String uuid) throws Exception {
        if (create.getParameterTypes().length == 6)
            return (String) create.invoke(vold, path, path, "fuse", uuid, "Windows", 72);
        return (String) create.invoke(vold, path, path, "fuse", uuid, "Windows");
    }

    private static void mount(String[] args, String uuid, Rs4aVolumeState state) throws Exception {
        BufferedReader control = reader(System.in);
        String token = control.readLine();
        if (token == null || token.isEmpty()) throw new EOFException("Session token missing");

        Class<?> api = Class.forName("android.os.IVold");
        Object binder = Class.forName("android.os.ServiceManager").getMethod("getService", String.class)
                .invoke(null, "vold");
        Object vold = Class.forName("android.os.IVold$Stub").getMethod("asInterface",
                Class.forName("android.os.IBinder")).invoke(null, binder);
        Method create = stubVolumeCreator(api);
        File mount = new File("/storage", uuid);
        ensureGuard(mount, uuid);
        String id = null;
        Process client = null;
        Exception primaryFailure = null;
        try {
            state.markActive(uuid);
            client = new ProcessBuilder(args[0], mount.getPath(), args[1])
                    .redirectError(ProcessBuilder.Redirect.INHERIT).start();
            final Process child = client;
            OutputStream input = child.getOutputStream();
            input.write((token + "\n").getBytes(StandardCharsets.UTF_8));
            input.flush();
            Thread disconnect = new Thread(() -> {
                try { while (control.read() != -1) {} }
                catch (IOException ignored) {}
                finally { try { input.close(); } catch (IOException ignored) {} }
            });
            disconnect.setDaemon(true);
            disconnect.start();
            try (BufferedReader status = reader(child.getInputStream())) {
                if (!"READY".equals(status.readLine())) throw new IOException("FUSE startup failed");
                // kUsb | kStubVisible, as defined by vold's Disk::Flags.
                id = createStubVolume(create, vold, mount.getPath(), uuid);
                state.markVolume(id);
                long deadline = System.nanoTime() + TimeUnit.SECONDS.toNanos(45);
                while (!findVolume(id, uuid, true) || !documentRootReady(uuid)) {
                    if (!child.isAlive()) throw new IOException("Storage connection closed");
                    if (System.nanoTime() >= deadline) {
                        if (create.getParameterTypes().length == 5)
                            throw new IOException("Legacy five-argument StubVolume was created but is not mounted or exposed by DocumentsProvider on this device (" + id + ")");
                        throw new IOException("Windows volume unavailable in DocumentsProvider; check that the device is unlocked");
                    }
                    Thread.sleep(250);
                }
                System.out.println("READY " + id + " " + uuid);
                System.out.flush();
                while (status.readLine() != null) {}
                if (child.waitFor() != 0) throw new IOException("FUSE service stopped unexpectedly");
            }
        } catch (Exception failure) {
            primaryFailure = failure;
            throw failure;
        } finally {
            try {
                cleanup(state, uuid, id, mount, client);
            } catch (Exception cleanupFailure) {
                if (primaryFailure == null) throw cleanupFailure;
                primaryFailure.addSuppressed(cleanupFailure);
            }
        }
    }

    private static void cleanup(Rs4aVolumeState state, String uuid, String id, File mount, Process client)
            throws Exception {
        Exception failure = null;
        try {
            if (id != null && id.equals(findStubVolume(uuid, id))) {
                verifyCleanupMount(mount, uuid);
                destroyVolume(id);
            }
        } catch (Exception error) {
            failure = error;
        }
        try {
            if (client != null) {
                client.getOutputStream().close();
                if (!client.waitFor(5, TimeUnit.SECONDS)) {
                    client.destroyForcibly();
                    client.waitFor();
                }
            }
        } catch (Exception error) {
            if (failure == null) failure = error; else failure.addSuppressed(error);
        }
        try {
            if (isOwnedMount(mount.getPath())) {
                if (new ProcessBuilder("umount", "-l", mount.getPath()).start().waitFor() != 0)
                    throw new IOException("Cannot detach simulated disk");
            }
            if (!isGuardMount(mount.getPath(), uuid))
                throw new IOException("Simulated disk write guard is missing or obscured");
            if (findStubVolume(uuid, id) != null)
                throw new IOException("Simulated disk is still active");
            if (id != null && new ProcessBuilder("sm", "forget", uuid).start().waitFor() != 0)
                throw new IOException("Cannot forget simulated disk");
        } catch (Exception error) {
            if (failure == null) failure = error; else failure.addSuppressed(error);
        }
        if (failure != null) throw failure;
        state.clearActive();
    }

    static String findStubVolume(String uuid, String expectedId) throws Exception {
        Process list = new ProcessBuilder("sm", "list-volumes", "all").redirectErrorStream(true).start();
        List<String> volumes = new ArrayList<>();
        try (BufferedReader lines = reader(list.getInputStream())) {
            String line;
            while ((line = lines.readLine()) != null) volumes.add(line);
        }
        if (list.waitFor() != 0) throw new IOException("Cannot list volumes");
        return findStubVolume(volumes, uuid, expectedId);
    }

    /**
     * 列出 state 里这个 UUID 的全部 stub 卷。force clean 需要它：一次中断就可能留下
     * 多个同 UUID 的卷，而 findStubVolume() 遇到重复会直接报错，不能让清理被卡死。
     */
    static List<String> stubVolumes(String uuid, String expectedId) throws Exception {
        Process list = new ProcessBuilder("sm", "list-volumes", "all").redirectErrorStream(true).start();
        List<String> volumes = new ArrayList<>();
        try (BufferedReader lines = reader(list.getInputStream())) {
            String line;
            while ((line = lines.readLine()) != null) volumes.add(line);
        }
        if (list.waitFor() != 0) throw new IOException("Cannot list volumes");
        return stubVolumes(volumes, uuid, expectedId);
    }

    static List<String> stubVolumes(List<String> volumes, String uuid, String expectedId) throws IOException {
        List<String> ids = new ArrayList<>();
        for (String line : volumes) {
            String[] fields = line.trim().split("\\s+");
            if (fields.length != 3) continue;
            if (fields[0].equals(expectedId) && !fields[2].equals(uuid))
                throw new IOException("Recorded stub ID belongs to another or incomplete volume");
            if (!fields[2].equals(uuid)) continue;
            if (!fields[0].startsWith("stub:"))
                throw new IOException("Volume UUID belongs to another volume");
            ids.add(fields[0]);
        }
        return ids;
    }

    static String findStubVolume(List<String> volumes, String uuid, String expectedId) throws IOException {
        String result = null;
        for (String line : volumes) {
            String[] fields = line.trim().split("\\s+");
            if (fields.length == 3 && fields[0].equals(expectedId) && !fields[2].equals(uuid))
                throw new IOException("Recorded stub ID belongs to another or incomplete volume");
            if (fields.length == 3 && fields[2].equals(uuid)) {
                if (!fields[0].startsWith("stub:"))
                    throw new IOException("Volume UUID belongs to another volume");
                if (result != null)
                    throw new IOException("Multiple stub volumes share this UUID; cannot verify ownership");
                result = fields[0];
            }
        }
        return result;
    }

    static void verifyCleanupMount(File mount, String uuid) throws Exception {
        if (isMountedAt(mount.getPath()) && !isOwnedMount(mount.getPath())
                && !isGuardMount(mount.getPath(), uuid))
            throw new IOException("Refusing to destroy a volume with an unknown filesystem");
    }

    static boolean hasIncompleteStubVolume() throws Exception {
        Process list = new ProcessBuilder("sm", "list-volumes", "stub").redirectErrorStream(true).start();
        boolean incomplete = false;
        try (BufferedReader lines = reader(list.getInputStream())) {
            String line;
            while ((line = lines.readLine()) != null) {
                String[] fields = line.trim().split("\\s+");
                if (fields.length == 3 && fields[0].startsWith("stub:") && fields[2].equals("null"))
                    incomplete = true;
            }
        }
        if (list.waitFor() != 0) throw new IOException("Cannot list stub volumes");
        return incomplete;
    }

    static void destroyVolume(String id) throws Exception {
        Class<?> api = Class.forName("android.os.IVold");
        Object binder = Class.forName("android.os.ServiceManager").getMethod("getService", String.class)
                .invoke(null, "vold");
        Object vold = Class.forName("android.os.IVold$Stub").getMethod("asInterface",
                Class.forName("android.os.IBinder")).invoke(null, binder);
        api.getMethod("destroyStubVolume", String.class).invoke(vold, id);
    }

    private static String topMountInfo(String path) throws IOException {
        List<String> matches = new ArrayList<>();
        try (BufferedReader mounts = new BufferedReader(new FileReader("/proc/self/mountinfo"))) {
            String line;
            while ((line = mounts.readLine()) != null) {
                String[] fields = line.split(" ", 6);
                if (fields.length >= 6 && fields[4].equals(path)) matches.add(line);
            }
        }
        String top = null;
        for (String line : matches) {
            String id = line.split(" ", 3)[0];
            boolean hasChild = false;
            for (String other : matches) {
                if (other.split(" ", 3)[1].equals(id)) hasChild = true;
            }
            if (!hasChild) {
                if (top != null) throw new IOException("Ambiguous mount stack at " + path);
                top = line;
            }
        }
        if (!matches.isEmpty() && top == null) throw new IOException("Invalid mount stack at " + path);
        return top;
    }

    static boolean isMountedAt(String path) throws IOException {
        return topMountInfo(path) != null;
    }

    static boolean isOwnedMount(String path) throws IOException {
        String line = topMountInfo(path);
        if (line == null) return false;
        int separator = line.indexOf(" - ");
        if (separator < 0) throw new IOException("Invalid mount information");
        String[] filesystem = line.substring(separator + 3).split(" ");
        return filesystem.length >= 2 && filesystem[0].startsWith("fuse.") && filesystem[1].equals("Windows");
    }

    private static boolean hasOption(String options, String expected) {
        for (String option : options.split(",")) if (option.equals(expected)) return true;
        return false;
    }

    private static int guardKind(String line, String uuid) throws IOException {
        if (line == null) return 0;
        int separator = line.indexOf(" - ");
        if (separator < 0) throw new IOException("Invalid mount information");
        String[] fields = line.substring(0, separator).split(" ");
        String[] filesystem = line.substring(separator + 3).split(" ");
        if (fields.length < 6 || filesystem.length < 3 || !filesystem[0].equals("tmpfs")
                || !filesystem[1].equals("rs4a-guard-" + uuid)) return 0;
        String mountOptions = fields[5];
        String superOptions = filesystem[2];
        if (!hasOption(superOptions, "mode=000")) return 0;
        // 旧版只读 tmpfs 屏障；升级时在 ensureGuard() 中替换。
        if (hasOption(mountOptions, "ro") && hasOption(superOptions, "ro")) return 1;
        // 新版受限 tmpfs：挂载项显示 rw，但没有剩余 inode 和空间，任何写入都会失败。
        if (hasOption(mountOptions, "rw") && hasOption(superOptions, "rw")
                && hasOption(superOptions, "nr_inodes=1")) return 2;
        return 0;
    }

    private static int topGuardKind(String path, String uuid) throws IOException {
        return guardKind(topMountInfo(path), uuid);
    }

    static boolean isGuardMount(String path, String uuid) throws Exception {
        if (topGuardKind(path, uuid) == 0) return false;
        Rs4aVolumeState.verify(new File(path), "directory", "0");
        return true;
    }

    /**
     * 挂载栈里任意一层是否存在本程序的只读屏障。stub 卷盖在屏障上时栈顶是
     * fuse.Windows，isGuardMount() 看不到底下那层 —— 但 rs4a-guard-&lt;uuid&gt;
     * 仍在，能证明这个路径归本程序所有。
     */
    static boolean hasGuardMountAt(String path, String uuid) throws IOException {
        try (BufferedReader mounts = new BufferedReader(new FileReader("/proc/self/mountinfo"))) {
            String line;
            while ((line = mounts.readLine()) != null) {
                String[] fields = line.split(" ", 6);
                if (fields.length < 6 || !fields[4].equals(path)) continue;
                int separator = line.indexOf(" - ");
                if (separator < 0) throw new IOException("Invalid mount information");
                String[] filesystem = line.substring(separator + 3).split(" ");
                if (filesystem.length >= 2 && filesystem[0].equals("tmpfs")
                        && filesystem[1].equals("rs4a-guard-" + uuid)) return true;
            }
        }
        return false;
    }

    static void ensureGuard(File mount, String uuid) throws Exception {
        int kind = topGuardKind(mount.getPath(), uuid);
        if (kind == 2) {
            Rs4aVolumeState.verify(mount, "directory", "0");
            return;
        }
        if (kind == 1) {
            if (new ProcessBuilder("umount", mount.getPath()).start().waitFor() != 0)
                throw new IOException("Cannot replace simulated disk write guard");
            if (isMountedAt(mount.getPath()))
                throw new IOException("Volume path is already in use");
        } else if (isMountedAt(mount.getPath()) || !mount.mkdir()) {
            throw new IOException("Volume path is already in use");
        }
        try {
            Rs4aVolumeState.verify(mount, "directory", "700");
            // tmpfs 的挂载项为 rw，否则部分工具会把屏障误认为原路径的只读挂载并尝试重新挂载。
            // mode=000、nr_inodes=1 和 size=1m 让屏障没有任何可分配 inode 或空间，仍拒绝写入。
            Process guard = new ProcessBuilder("mount", "-t", "tmpfs", "-o",
                    "rw,mode=000,nr_inodes=1,size=1m,nosuid,nodev,noexec", "rs4a-guard-" + uuid, mount.getPath())
                    .redirectError(ProcessBuilder.Redirect.INHERIT).start();
            if (guard.waitFor() != 0 || topGuardKind(mount.getPath(), uuid) != 2)
                throw new IOException("Cannot install simulated disk write guard");
        } catch (Exception failure) {
            if (!isMountedAt(mount.getPath()) && !mount.delete())
                failure.addSuppressed(new IOException("Cannot remove failed guard directory"));
            throw failure;
        }
    }
}

// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

import java.io.BufferedReader;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.RandomAccessFile;
import java.nio.channels.FileChannel;
import java.nio.channels.FileLock;
import java.nio.charset.StandardCharsets;
import java.nio.file.DirectoryStream;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.nio.file.SecureDirectoryStream;
import java.nio.file.StandardCopyOption;
import java.nio.file.attribute.BasicFileAttributeView;
import java.nio.file.attribute.BasicFileAttributes;
import java.util.ArrayList;
import java.util.List;
import java.util.UUID;

final class Rs4aVolumeState implements AutoCloseable {
    private static final String UUID_PATTERN = "[0-9A-F]{8}-[0-9A-F]{4}-[0-9A-F]{4}-[0-9A-F]{4}-[0-9A-F]{12}";
    private final File directory;
    private final RandomAccessFile lockFile;
    private final FileChannel channel;
    private final FileLock lock;

    Rs4aVolumeState(File directory) throws Exception {
        this.directory = directory;
        if (!directory.mkdir() && !directory.isDirectory()) throw new IOException("Cannot create volume state directory");
        verify(directory, "directory", "700");
        File path = file("volume.lock");
        if (!path.createNewFile() && !path.isFile()) throw new IOException("Invalid volume lock");
        verify(path, "regular file", "600");
        lockFile = new RandomAccessFile(path, "rw");
        channel = lockFile.getChannel();
        FileLock acquired = channel.tryLock();
        if (acquired == null) {
            channel.close();
            lockFile.close();
            throw new IOException("Another simulated disk session is running");
        }
        lock = acquired;
    }

    private File file(String name) throws IOException {
        File result = new File(directory, name);
        if (!result.getCanonicalPath().equals(result.getAbsolutePath())) throw new IOException("Symbolic link in volume state");
        return result;
    }

    static void verify(File path, String type, String mode) throws Exception {
        if (!path.getCanonicalPath().equals(path.getAbsolutePath())) throw new IOException("Symbolic link in volume state");
        Process stat = new ProcessBuilder("stat", "-c", "%u:%a:%F", path.getPath()).redirectErrorStream(true).start();
        String output;
        try (BufferedReader lines = new BufferedReader(new InputStreamReader(stat.getInputStream(), StandardCharsets.UTF_8))) {
            output = lines.readLine();
        }
        boolean matches = ("0:" + mode + ":" + type).equals(output)
                || (type.equals("regular file") && ("0:" + mode + ":regular empty file").equals(output));
        if (stat.waitFor() != 0 || !matches)
            throw new IOException("Unsafe ownership or permissions for " + path);
    }

    private String read(String name, String pattern) throws Exception {
        File path = file(name);
        if (!path.exists()) return null;
        verify(path, "regular file", "600");
        if (path.length() > 64) throw new IOException("Invalid volume state: " + name);
        String value = new String(Files.readAllBytes(path.toPath()), StandardCharsets.US_ASCII).trim();
        if (!value.matches(pattern)) throw new IOException("Invalid volume state: " + name);
        return value;
    }

    private void write(String name, String value) throws Exception {
        File target = file(name);
        if (target.exists()) verify(target, "regular file", "600");
        File temporary = File.createTempFile("state-", ".tmp", directory);
        try {
            verify(temporary, "regular file", "600");
            try (FileOutputStream stream = new FileOutputStream(temporary)) {
                stream.write((value + "\n").getBytes(StandardCharsets.US_ASCII));
                stream.getFD().sync();
            }
            Files.move(temporary.toPath(), target.toPath(), StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING);
        } finally {
            if (temporary.exists() && !temporary.delete()) throw new IOException("Cannot remove temporary state");
        }
    }

    String uuid() throws Exception {
        String value = read("volume-uuid", UUID_PATTERN);
        if (value == null) {
            if (read("active-uuid", UUID_PATTERN) != null || read("active-id", "stub:[0-9]+") != null)
                throw new IOException("Volume UUID is missing while recovery state exists");
            value = UUID.randomUUID().toString().toUpperCase(java.util.Locale.ROOT);
            write("volume-uuid", value);
        }
        return value;
    }

    void reset() throws Exception {
        String uuid = read("volume-uuid", UUID_PATTERN);
        if (uuid == null) {
            if (read("active-uuid", UUID_PATTERN) != null || read("active-id", "stub:[0-9]+") != null)
                throw new IOException("Volume UUID is missing while recovery state exists");
            return;
        }
        recover(uuid);
        if (!file("volume-uuid").delete()) throw new IOException("Cannot reset volume UUID");
    }

    void markActive(String uuid) throws Exception { write("active-uuid", uuid); }

    void markVolume(String id) throws Exception {
        if (id == null || !id.matches("stub:[0-9]+")) throw new IOException("Invalid stub volume ID");
        write("active-id", id);
    }

    void clearActive() throws Exception {
        File id = file("active-id");
        if (id.exists() && !id.delete()) throw new IOException("Cannot clear volume ID");
        File active = file("active-uuid");
        if (active.exists() && !active.delete()) throw new IOException("Cannot clear volume recovery state");
    }

    void checkNoExistingClient() throws Exception {
        int self = (Integer)Class.forName("android.os.Process").getMethod("myPid").invoke(null);
        Process ps = new ProcessBuilder("ps", "-A", "-o", "PID,ARGS").redirectErrorStream(true).start();
        List<String> commands = new ArrayList<>();
        try (BufferedReader lines = new BufferedReader(new InputStreamReader(ps.getInputStream(), StandardCharsets.UTF_8))) {
            String line;
            while ((line = lines.readLine()) != null) commands.add(line.trim());
        }
        if (ps.waitFor() != 0) throw new IOException("Cannot check existing disk sessions");
        for (String line : commands) {
            String[] fields = line.split("\\s+", 2);
            if (fields.length != 2 || fields[0].equals(Integer.toString(self))) continue;
            String command = fields[1];
            if (command.matches("^rs4a-diskclient-(arm64|arm|x86|x86_64) /storage/.*") ||
                    command.matches("^/data/local/rs4a-disk-[^ ]+/rs4a-diskclient-(arm64|arm|x86|x86_64) /storage/.*") ||
                    command.startsWith("app_process /system/bin Rs4aVolume "))
                throw new IOException("Another simulated disk client is still running");
        }
    }

    private static void checkNoMountUnder(File root) throws IOException {
        String path = root.getAbsolutePath();
        try (BufferedReader mounts = new BufferedReader(new java.io.FileReader("/proc/self/mountinfo"))) {
            String line;
            while ((line = mounts.readLine()) != null) {
                String[] fields = line.split(" ", 6);
                if (fields.length < 6) throw new IOException("Invalid mount information");
                String target = fields[4].replace("\\040", " ").replace("\\011", "\t")
                        .replace("\\012", "\n").replace("\\134", "\\");
                if (target.equals(path) || target.startsWith(path + "/"))
                    throw new IOException("Refusing to clean a directory containing a filesystem mount");
            }
        }
    }

    private static void visitContents(SecureDirectoryStream<Path> directory, long[] counts,
                                      boolean remove, boolean emptyOnly) throws IOException {
        for (Path entry : directory) {
            Path name = entry.getFileName();
            BasicFileAttributeView view = directory.getFileAttributeView(name,
                    BasicFileAttributeView.class, LinkOption.NOFOLLOW_LINKS);
            if (view == null) throw new IOException("Cannot inspect a volume directory entry");
            BasicFileAttributes attributes = view.readAttributes();
            if (attributes.isDirectory()) {
                if (!remove) counts[0]++;
                try (SecureDirectoryStream<Path> child = directory.newDirectoryStream(name, LinkOption.NOFOLLOW_LINKS)) {
                    visitContents(child, counts, remove, emptyOnly);
                }
                if (remove) directory.deleteDirectory(name);
            } else {
                if (!remove) counts[1]++;
                else if (emptyOnly) throw new IOException("A file appeared during empty-directory cleanup");
                else directory.deleteFile(name);
            }
        }
    }

    static long[] inspectOrClean(File mount, boolean remove, boolean emptyOnly) throws Exception {
        checkNoMountUnder(mount);
        verify(mount, "directory", "700");
        long[] counts = new long[2];
        try (DirectoryStream<Path> parent = Files.newDirectoryStream(mount.getParentFile().toPath())) {
            if (!(parent instanceof SecureDirectoryStream))
                throw new IOException("Secure directory cleanup is not supported on this device");
            SecureDirectoryStream<Path> secure = (SecureDirectoryStream<Path>)parent;
            Path name = mount.toPath().getFileName();
            if (!remove || emptyOnly) {
                try (SecureDirectoryStream<Path> directory = secure.newDirectoryStream(name, LinkOption.NOFOLLOW_LINKS)) {
                    visitContents(directory, counts, false, false);
                }
                if (remove && counts[1] != 0) return counts;
            }
            if (remove) {
                checkNoMountUnder(mount);
                try (SecureDirectoryStream<Path> directory = secure.newDirectoryStream(name, LinkOption.NOFOLLOW_LINKS)) {
                    visitContents(directory, counts, true, emptyOnly);
                }
                secure.deleteDirectory(name);
            }
        }
        return counts;
    }

    private static void reportResidue(String uuid, long[] counts) {
        System.out.println("RESIDUE " + uuid + " " + counts[0] + " " + counts[1]);
        System.out.flush();
    }

    void cleanMount(boolean emptyOnly) throws Exception {
        String uuid = read("volume-uuid", UUID_PATTERN);
        if (uuid == null) throw new IOException("No simulated disk UUID to clean");
        String active = read("active-uuid", UUID_PATTERN);
        String recordedId = read("active-id", "stub:[0-9]+");
        if (active != null && !active.equals(uuid)) throw new IOException("Volume recovery UUID does not match");
        if (active == null && recordedId != null) throw new IOException("Incomplete volume recovery state");
        checkNoExistingClient();
        if (active != null && recordedId == null && Rs4aVolume.hasIncompleteStubVolume())
            throw new IOException("Cannot verify ownership of an incomplete stub volume");
        File mount = new File("/storage", uuid);
        if (Rs4aVolume.isGuardMount(mount.getPath(), uuid)) {
            recover(uuid);
            return;
        }
        if (Rs4aVolume.findStubVolume(uuid, recordedId) != null)
            throw new IOException("Unmount the simulated disk before cleanup");
        if (Rs4aVolume.isMountedAt(mount.getPath())) {
            throw new IOException("Refusing to clean a mounted or unknown filesystem");
        } else if (mount.exists()) {
            if (active == null) throw new IOException("Cannot verify ownership of volume directory");
            long[] counts = inspectOrClean(mount, true, emptyOnly);
            if (emptyOnly && counts[1] != 0) {
                reportResidue(uuid, counts);
                throw new IOException("Volume directory contains files; cleanup was cancelled");
            }
        }
        recover(uuid);
    }

    void forceRecover() throws Exception {
        String uuid = read("volume-uuid", UUID_PATTERN);
        if (uuid == null) throw new IOException("No simulated disk UUID to clean");
        String active = read("active-uuid", UUID_PATTERN);
        String recordedId = read("active-id", "stub:[0-9]+");
        if (active != null && !active.equals(uuid)) throw new IOException("Volume recovery UUID does not match");
        if (active == null && recordedId != null) throw new IOException("Incomplete volume recovery state");
        checkNoExistingClient();
        File mount = new File("/storage", uuid);
        // 已持有 volume.lock：同一 UUID 的 stub 卷不可能还有活着的会话，都是残留。
        // 一次中断就可能留下多个（findStubVolume 遇重复直接报错），所以这里自己
        // 列出来逐个销毁，别让“多个卷共享同一 UUID”把强制清理卡死。
        List<String> stale = Rs4aVolume.stubVolumes(uuid, recordedId);
        if (recordedId == null && !stale.isEmpty()
                && !Rs4aVolume.hasGuardMountAt(mount.getPath(), uuid))
            throw new IOException("Cannot verify ownership of unrecorded stub volume");
        for (String id : stale) Rs4aVolume.destroyVolume(id);
        if (!Rs4aVolume.stubVolumes(uuid, recordedId).isEmpty())
            throw new IOException("Stale volume is still active");
        if (active == null && recordedId == null && !stale.isEmpty()
                && new ProcessBuilder("sm", "forget", uuid).start().waitFor() != 0)
            throw new IOException("Cannot forget stale volume");
        recover(uuid);
    }

    void recover(String uuid) throws Exception {
        String active = read("active-uuid", UUID_PATTERN);
        String recordedId = read("active-id", "stub:[0-9]+");
        if (active != null && !active.equals(uuid)) throw new IOException("Volume recovery UUID does not match");
        if (active == null && recordedId != null) throw new IOException("Incomplete volume recovery state");
        File mount = new File("/storage", uuid);
        String id = Rs4aVolume.findStubVolume(uuid, recordedId);
        boolean mounted = Rs4aVolume.isMountedAt(mount.getPath());
        if (active == null) {
            if (id != null || (mounted && !Rs4aVolume.isGuardMount(mount.getPath(), uuid))
                    || (!mounted && mount.exists()))
                throw new IOException("Volume path or UUID is already in use");
            return;
        }
        checkNoExistingClient();
        if (recordedId == null && Rs4aVolume.hasIncompleteStubVolume())
            throw new IOException("Cannot verify ownership of an incomplete stub volume");
        if (id != null && !id.equals(recordedId))
            throw new IOException("Cannot verify ownership of stale stub volume");
        if (mounted) Rs4aVolume.verifyCleanupMount(mount, uuid);
        if (id != null) Rs4aVolume.destroyVolume(id);
        if (Rs4aVolume.isOwnedMount(mount.getPath()) &&
                new ProcessBuilder("umount", "-l", mount.getPath()).start().waitFor() != 0)
            throw new IOException("Cannot detach stale simulated disk");
        boolean guarded = Rs4aVolume.isGuardMount(mount.getPath(), uuid);
        if (Rs4aVolume.isMountedAt(mount.getPath()) && !guarded)
            throw new IOException("Unexpected filesystem at stale volume path");
        if (!guarded && mount.exists()) {
            verify(mount, "directory", "700");
            if (!mount.delete()) {
                reportResidue(uuid, inspectOrClean(mount, false, true));
                throw new IOException("Cannot remove stale volume directory");
            }
        }
        if (recordedId != null && new ProcessBuilder("sm", "forget", uuid).start().waitFor() != 0)
            throw new IOException("Cannot forget stale volume");
        if (Rs4aVolume.findStubVolume(uuid, recordedId) != null
                || (Rs4aVolume.isMountedAt(mount.getPath())
                    && !Rs4aVolume.isGuardMount(mount.getPath(), uuid)))
            throw new IOException("Stale volume is still active");
        clearActive();
    }

    @Override public void close() throws IOException {
        try { lock.release(); } finally { try { channel.close(); } finally { lockFile.close(); } }
    }
}

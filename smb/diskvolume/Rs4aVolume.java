import java.io.*;
import java.lang.reflect.Method;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.*;

public final class Rs4aVolume {
    private static final String UUID = "[0-9A-F]{8}-[0-9A-F]{4}-[0-9A-F]{4}-[0-9A-F]{4}-[0-9A-F]{12}";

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
        return list.waitFor() == 0 && found;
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

    public static void main(String[] args) throws Exception {
        if (args.length != 3 || !args[2].matches(UUID))
            throw new IllegalArgumentException("Expected diskclient, abstract socket and session UUID");
        BufferedReader control = reader(System.in);
        String token = control.readLine();
        if (token == null || token.isEmpty()) throw new EOFException("Session token missing");

        Class<?> api = Class.forName("android.os.IVold");
        Object binder = Class.forName("android.os.ServiceManager").getMethod("getService", String.class)
                .invoke(null, "vold");
        Object vold = Class.forName("android.os.IVold$Stub").getMethod("asInterface",
                Class.forName("android.os.IBinder")).invoke(null, binder);
        Method create = api.getMethod("createStubVolume", String.class, String.class, String.class,
                String.class, String.class, int.class);
        Method destroy = api.getMethod("destroyStubVolume", String.class);
        File mount = new File("/storage", args[2]);
        if (!mount.mkdir()) throw new IOException("Cannot create unique mount directory");
        String id = null;
        Process client = null;
        try {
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
                id = (String)create.invoke(vold, mount.getPath(), mount.getPath(), "fuse",
                        args[2], "Windows", 72);
                long deadline = System.nanoTime() + TimeUnit.SECONDS.toNanos(45);
                while (!findVolume(id, args[2], true) || !documentRootReady(args[2])) {
                    if (!child.isAlive()) throw new IOException("Storage connection closed");
                    if (System.nanoTime() >= deadline) throw new IOException("Windows volume unavailable in DocumentsProvider; check that the device is unlocked");
                    Thread.sleep(250);
                }
                System.out.println("READY " + id);
                System.out.flush();
                while (status.readLine() != null) {}
                if (child.waitFor() != 0) throw new IOException("FUSE service stopped unexpectedly");
            }
        } finally {
            try {
                if (id != null) {
                    try {
                        destroy.invoke(vold, id);
                    } catch (ReflectiveOperationException failure) {
                        // Obtain a fresh binder if vold restarted during teardown.
                        Object service = Class.forName("android.os.ServiceManager")
                                .getMethod("getService", String.class).invoke(null, "vold");
                        Object fresh = Class.forName("android.os.IVold$Stub")
                                .getMethod("asInterface", Class.forName("android.os.IBinder"))
                                .invoke(null, service);
                        // A restarted vold can reuse a stub ID; match the session UUID as well.
                        if (findVolume(id, args[2], false)) destroy.invoke(fresh, id);
                    }
                }
            } finally {
                try {
                    if (client != null) {
                        try { client.getOutputStream().close(); } catch (IOException ignored) {}
                        if (!client.waitFor(5, TimeUnit.SECONDS)) {
                            client.destroyForcibly();
                            client.waitFor();
                        }
                    }
                } finally {
                    try {
                        if (isMountedAt(mount.getPath()) &&
                                new ProcessBuilder("umount", "-l", mount.getPath()).start().waitFor() != 0)
                            System.err.println("Could not detach " + mount);
                        if (!mount.delete()) System.err.println("Could not remove " + mount);
                    } finally {
                        if (id != null && new ProcessBuilder("sm", "forget", args[2]).start().waitFor() != 0)
                            System.err.println("Could not forget " + args[2]);
                    }
                }
            }
        }
    }
    private static boolean isMountedAt(String path) throws IOException {
        try (BufferedReader mounts = new BufferedReader(new FileReader("/proc/self/mountinfo"))) {
            String line;
            while ((line = mounts.readLine()) != null) {
                String[] fields = line.split(" ", 6);
                if (fields.length >= 5 && fields[4].equals(path)) return true;
            }
        }
        return false;
    }
}

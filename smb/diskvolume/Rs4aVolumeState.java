import java.io.BufferedReader;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.RandomAccessFile;
import java.nio.channels.FileChannel;
import java.nio.channels.FileLock;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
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
            if (command.startsWith("rs4a-diskclient-arm64 /storage/") ||
                    command.matches("^/data/local/rs4a-disk-[^ ]+/rs4a-diskclient-arm64 /storage/.*") ||
                    command.startsWith("app_process /system/bin Rs4aVolume "))
                throw new IOException("Another simulated disk client is still running");
        }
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
            if (id != null || mounted || mount.exists())
                throw new IOException("Volume path or UUID is already in use");
            return;
        }
        checkNoExistingClient();
        if (recordedId == null && Rs4aVolume.hasIncompleteStubVolume())
            throw new IOException("Cannot verify ownership of an incomplete stub volume");
        if (id != null && !id.equals(recordedId))
            throw new IOException("Cannot verify ownership of stale stub volume");
        if (mounted && !Rs4aVolume.isOwnedMount(mount.getPath()))
            throw new IOException("Refusing to detach an unknown filesystem");
        if (id != null) Rs4aVolume.destroyVolume(id);
        if (Rs4aVolume.isMountedAt(mount.getPath()) &&
                new ProcessBuilder("umount", "-l", mount.getPath()).start().waitFor() != 0)
            throw new IOException("Cannot detach stale simulated disk");
        if (mount.exists()) {
            verify(mount, "directory", "700");
            if (!mount.delete()) throw new IOException("Cannot remove stale volume directory");
        }
        if (recordedId != null && new ProcessBuilder("sm", "forget", uuid).start().waitFor() != 0)
            throw new IOException("Cannot forget stale volume");
        if (Rs4aVolume.findStubVolume(uuid, recordedId) != null || Rs4aVolume.isMountedAt(mount.getPath()))
            throw new IOException("Stale volume is still active");
        clearActive();
    }

    @Override public void close() throws IOException {
        try { lock.release(); } finally { try { channel.close(); } finally { lockFile.close(); } }
    }
}

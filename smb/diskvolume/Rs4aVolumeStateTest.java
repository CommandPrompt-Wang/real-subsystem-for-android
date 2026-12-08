import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

public final class Rs4aVolumeStateTest {
    public static void main(String[] args) throws Exception {
        File directory = new File(args[0]);
        if (args.length == 2) {
            try (Rs4aVolumeState ignored = new Rs4aVolumeState(directory)) {
                throw new AssertionError("Concurrent session acquired the lock");
            } catch (java.io.IOException expected) {
                if (!expected.getMessage().contains("Another simulated disk session")) throw expected;
            }
            return;
        }
        String first;
        System.out.println("Checking UUID and lock");
        try (Rs4aVolumeState state = new Rs4aVolumeState(directory)) {
            System.out.println("Lock acquired");
            first = state.uuid();
            System.out.println("UUID created");
            if (!first.equals(state.uuid())) throw new AssertionError("UUID changed within a session");
            Process contender = new ProcessBuilder("app_process", "/system/bin", "Rs4aVolumeStateTest",
                    directory.getPath(), "contend").inheritIO().start();
            if (contender.waitFor() != 0) throw new AssertionError("Lock contention failed");
        }
        System.out.println("Checking persistence and reset");
        try (Rs4aVolumeState state = new Rs4aVolumeState(directory)) {
            if (!first.equals(state.uuid())) throw new AssertionError("UUID changed across sessions");
            state.markActive(first);
            try {
                state.recover("00000000-0000-0000-0000-000000000000");
                throw new AssertionError("Mismatched recovery state was accepted");
            } catch (java.io.IOException expected) {
                if (!expected.getMessage().contains("does not match")) throw expected;
            }
            state.clearActive();
            state.reset();
            if (first.equals(state.uuid())) throw new AssertionError("Reset did not change UUID");
        }
        System.out.println("Checking malformed state");
        File uuidFile = new File(directory, "volume-uuid");
        Files.write(uuidFile.toPath(), "invalid\n".getBytes(StandardCharsets.US_ASCII));
        try (Rs4aVolumeState state = new Rs4aVolumeState(directory)) {
            try {
                state.uuid();
                throw new AssertionError("Invalid UUID was accepted");
            } catch (java.io.IOException expected) {
                if (!expected.getMessage().contains("Invalid volume state")) throw expected;
            }
        }
        Files.write(uuidFile.toPath(), (first + "\n").getBytes(StandardCharsets.US_ASCII));
        if (!uuidFile.setReadable(true, false)) throw new AssertionError("Cannot change test permissions");
        try (Rs4aVolumeState state = new Rs4aVolumeState(directory)) {
            try {
                state.uuid();
                throw new AssertionError("Unsafe state permissions were accepted");
            } catch (java.io.IOException expected) {
                if (!expected.getMessage().contains("Unsafe ownership or permissions")) throw expected;
            }
        }
        Files.delete(uuidFile.toPath());
        File target = new File(directory, "test-target");
        Files.write(target.toPath(), (first + "\n").getBytes(StandardCharsets.US_ASCII));
        Files.createSymbolicLink(uuidFile.toPath(), target.toPath());
        try (Rs4aVolumeState state = new Rs4aVolumeState(directory)) {
            try {
                state.uuid();
                throw new AssertionError("Symbolic link in state was accepted");
            } catch (java.io.IOException expected) {
                if (!expected.getMessage().contains("Symbolic link")) throw expected;
            }
        }
        Files.delete(uuidFile.toPath());
        Files.delete(target.toPath());
        System.out.println("PASS");
    }
}

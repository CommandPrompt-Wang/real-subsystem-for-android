// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.Arrays;

public final class Rs4aVolumeStateTest {
    private static void checkStubVolumeLists() throws Exception {
        String uuid = "00000000-0000-0000-0000-000000000001";
        String other = "00000000-0000-0000-0000-000000000002";
        java.util.List<String> volumes = Arrays.asList(
                "private mounted null",
                "stub:1 mounted " + uuid,
                "stub:2 unmounted " + uuid,
                "stub:3 mounted null",
                "stub:4 mounted " + other);
        if (!Arrays.asList("stub:1", "stub:2").equals(Rs4aVolume.stubVolumes(volumes, uuid, null)))
            throw new AssertionError("Stub volumes were not collected");
        if (!Rs4aVolume.stubVolumes(volumes, other, "stub:4").equals(Arrays.asList("stub:4")))
            throw new AssertionError("Recorded stub volume was not collected");
        try {
            Rs4aVolume.stubVolumes(volumes, uuid, "stub:4");
            throw new AssertionError("Recorded stub ID from another UUID was accepted");
        } catch (java.io.IOException expected) {
            if (!expected.getMessage().contains("Recorded stub ID")) throw expected;
        }
    }

    private static void checkRecovery(File directory) throws Exception {
        boolean isolated = false;
        for (String line : Files.readAllLines(new File("/proc/self/mountinfo").toPath(), StandardCharsets.UTF_8)) {
            if (line.contains(" /storage ") && line.contains(" - tmpfs rs4a-test-isolated-storage ")) isolated = true;
        }
        if (!isolated) throw new AssertionError("Test requires isolated storage");
        try (Rs4aVolumeState state = new Rs4aVolumeState(directory)) {
            try {
                state.forceRecover();
                throw new AssertionError("Cleanup accepted a missing UUID");
            } catch (java.io.IOException expected) {
                if (!expected.getMessage().contains("No simulated disk UUID")) throw expected;
            }
            String uuid = state.uuid();
            File mount = new File("/storage", uuid);
            File android = new File(mount, "Android");
            if (!mount.mkdir() || !android.mkdir()) throw new AssertionError("Cannot create stale volume");
            File data = new File(android, "file");
            Files.write(data.toPath(), "preserve".getBytes(StandardCharsets.US_ASCII));
            state.markActive(uuid);
            try {
                state.recover(uuid);
                throw new AssertionError("Nonempty stale volume was accepted");
            } catch (java.io.IOException expected) {
                if (!expected.getMessage().contains("Cannot remove stale volume")) throw expected;
            }
            try {
                state.cleanMount(true);
                throw new AssertionError("Empty-only cleanup accepted a file");
            } catch (java.io.IOException expected) {
                if (!expected.getMessage().contains("contains files")) throw expected;
            }
            if (!"preserve".equals(new String(Files.readAllBytes(data.toPath()), StandardCharsets.US_ASCII)))
                throw new AssertionError("Safe cleanup changed data");
            Files.delete(data.toPath());
            state.cleanMount(true);
            if (mount.exists()) throw new AssertionError("Empty stale volume was not removed");
            Rs4aVolume.ensureGuard(mount, uuid);
            state.markActive(uuid);
            state.cleanMount(true);
            state.recover(uuid);
            if (!Rs4aVolume.isGuardMount(mount.getPath(), uuid)) throw new AssertionError("Guard was not retained");
            if (new ProcessBuilder("umount", mount.getPath()).start().waitFor() != 0 || !mount.delete())
                throw new AssertionError("Cannot remove test guard");
            if (!mount.mkdir() || !android.mkdir()) throw new AssertionError("Cannot create forced cleanup test");
            Files.write(data.toPath(), "delete".getBytes(StandardCharsets.US_ASCII));
            state.markActive(uuid);
            state.cleanMount(false);
            if (mount.exists()) throw new AssertionError("Forced cleanup did not remove the tree");
            if (!mount.mkdir() || !android.mkdir()) throw new AssertionError("Cannot create recovery test");
            Files.write(data.toPath(), "preserve".getBytes(StandardCharsets.US_ASCII));
            state.markActive(uuid);
            try {
                state.forceRecover();
                throw new AssertionError("Force recovery deleted a nonempty directory");
            } catch (java.io.IOException expected) {
                if (!expected.getMessage().contains("Cannot remove stale volume")) throw expected;
            }
            if (!"preserve".equals(new String(Files.readAllBytes(data.toPath()), StandardCharsets.US_ASCII)))
                throw new AssertionError("Force recovery changed data");
            Files.delete(data.toPath());
            Files.delete(android.toPath());
            state.forceRecover();
            if (mount.exists()) throw new AssertionError("Force recovery did not remove empty stale directory");
        }
    }

    private static void checkCleanup(File directory) throws Exception {
        File mount = new File(directory, "cleanup-test");
        File sub = new File(mount, "sub");
        File empty = new File(sub, "empty");
        if (!mount.mkdir() || !sub.mkdir() || !empty.mkdir()) throw new AssertionError("Cannot create cleanup test");
        File data = new File(sub, "data");
        Files.write(data.toPath(), "preserve".getBytes(StandardCharsets.US_ASCII));
        File outside = new File(directory, "outside-test");
        Files.write(outside.toPath(), "outside".getBytes(StandardCharsets.US_ASCII));
        Files.createSymbolicLink(new File(mount, "link").toPath(), outside.toPath());
        long[] counts = Rs4aVolumeState.inspectOrClean(mount, true, true);
        if (counts[0] != 2 || counts[1] != 2 || !data.exists() || !empty.isDirectory())
            throw new AssertionError("Safe cleanup did not preserve a nonempty tree");
        Rs4aVolumeState.inspectOrClean(mount, true, false);
        if (mount.exists() || !"outside".equals(new String(Files.readAllBytes(outside.toPath()), StandardCharsets.US_ASCII)))
            throw new AssertionError("Forced cleanup followed a symbolic link");
        Files.delete(outside.toPath());
        if (!mount.mkdir() || !sub.mkdir()) throw new AssertionError("Cannot create empty cleanup test");
        counts = Rs4aVolumeState.inspectOrClean(mount, true, true);
        if (counts[0] != 1 || counts[1] != 0 || mount.exists())
            throw new AssertionError("Empty directory cleanup failed");
        if (!mount.mkdir() || !sub.mkdir()) throw new AssertionError("Cannot create mount cleanup test");
        if (new ProcessBuilder("mount", "-t", "tmpfs", "rs4a-test-nested", sub.getPath()).start().waitFor() != 0)
            throw new AssertionError("Cannot create nested test mount");
        try {
            try {
                Rs4aVolumeState.inspectOrClean(mount, true, false);
                throw new AssertionError("Nested mount was accepted");
            } catch (java.io.IOException expected) {
                if (!expected.getMessage().contains("filesystem mount")) throw expected;
            }
        } finally {
            if (new ProcessBuilder("umount", sub.getPath()).start().waitFor() != 0)
                throw new AssertionError("Cannot unmount nested test mount");
            Files.delete(sub.toPath());
            Files.delete(mount.toPath());
        }
    }

    private static String topMountInfo(File path) throws Exception {
        String top = null;
        for (String line : Files.readAllLines(new File("/proc/self/mountinfo").toPath(), StandardCharsets.UTF_8)) {
            String[] fields = line.split(" ", 6);
            if (fields.length >= 6 && fields[4].equals(path.getPath())) top = line;
        }
        return top;
    }

    private static void checkGuard(File directory) throws Exception {
        String uuid = "00000000-0000-0000-0000-000000000001";
        File mount = new File(directory, "guard-test");
        Rs4aVolume.ensureGuard(mount, uuid);
        try {
            if (!Rs4aVolume.isGuardMount(mount.getPath(), uuid))
                throw new AssertionError("Guard was not recognized");
            String info = topMountInfo(mount);
            if (info == null || !info.contains(" rw,") || !info.contains("nr_inodes=1"))
                throw new AssertionError("Guard is not the constrained rw tmpfs");
            Rs4aVolume.verifyCleanupMount(mount, uuid);
            if (new ProcessBuilder("mkdir", new File(mount, "blocked").getPath()).start().waitFor() == 0)
                throw new AssertionError("Guard allowed a write");
            Rs4aVolume.ensureGuard(mount, uuid);
            if (new ProcessBuilder("mount", "-t", "tmpfs", "-o", "rw,mode=700",
                    "rs4a-test-overlay", mount.getPath()).start().waitFor() != 0)
                throw new AssertionError("Cannot mount test overlay");
            try {
                if (!Rs4aVolume.isMountedAt(mount.getPath()) || Rs4aVolume.isGuardMount(mount.getPath(), uuid))
                    throw new AssertionError("Covered guard was treated as the top mount");
                try {
                    Rs4aVolume.ensureGuard(mount, uuid);
                    throw new AssertionError("Unknown overlay was accepted");
                } catch (java.io.IOException expected) {
                    if (!expected.getMessage().contains("already in use")) throw expected;
                }
                try {
                    Rs4aVolume.verifyCleanupMount(mount, uuid);
                    throw new AssertionError("Unknown overlay was accepted during cleanup");
                } catch (java.io.IOException expected) {
                    if (!expected.getMessage().contains("unknown filesystem")) throw expected;
                }
            } finally {
                if (new ProcessBuilder("umount", mount.getPath()).start().waitFor() != 0)
                    throw new AssertionError("Cannot unmount test overlay");
            }
            if (!Rs4aVolume.isGuardMount(mount.getPath(), uuid)
                    || new ProcessBuilder("mkdir", new File(mount, "blocked").getPath()).start().waitFor() == 0)
                throw new AssertionError("Guard did not protect the path after unmount");
        } finally {
            if (new ProcessBuilder("umount", mount.getPath()).start().waitFor() != 0)
                throw new AssertionError("Cannot unmount test guard");
            if (!mount.delete()) throw new AssertionError("Cannot remove test directory");
        }
        File legacy = new File(directory, "legacy-guard-test");
        if (!legacy.mkdir()) throw new AssertionError("Cannot create legacy guard test directory");
        try {
            if (new ProcessBuilder("mount", "-t", "tmpfs", "-o", "ro,mode=000,nosuid,nodev,noexec",
                    "rs4a-guard-" + uuid, legacy.getPath()).start().waitFor() != 0)
                throw new AssertionError("Cannot mount legacy guard");
            Rs4aVolume.ensureGuard(legacy, uuid);
            String info = topMountInfo(legacy);
            if (info == null || !info.contains(" rw,") || !info.contains("nr_inodes=1")
                    || !Rs4aVolume.isGuardMount(legacy.getPath(), uuid)
                    || new ProcessBuilder("mkdir", new File(legacy, "blocked").getPath()).start().waitFor() == 0)
                throw new AssertionError("Legacy guard was not upgraded");
        } finally {
            if (new ProcessBuilder("umount", legacy.getPath()).start().waitFor() != 0)
                throw new AssertionError("Cannot unmount upgraded guard");
            if (!legacy.delete()) throw new AssertionError("Cannot remove legacy guard directory");
        }
        File occupied = new File(directory, "occupied-test");
        if (!occupied.mkdir()) throw new AssertionError("Cannot create occupied test directory");
        File data = new File(occupied, "data");
        Files.write(data.toPath(), "preserve".getBytes(StandardCharsets.US_ASCII));
        try {
            try {
                Rs4aVolume.ensureGuard(occupied, uuid);
                throw new AssertionError("Occupied path was accepted");
            } catch (java.io.IOException expected) {
                if (!expected.getMessage().contains("already in use")) throw expected;
            }
            if (!"preserve".equals(new String(Files.readAllBytes(data.toPath()), StandardCharsets.US_ASCII)))
                throw new AssertionError("Existing data was changed");
        } finally {
            Files.delete(data.toPath());
            Files.delete(occupied.toPath());
        }
    }

    public static void main(String[] args) throws Exception {
        if (args.length == 1 && args[0].equals("--parse")) {
            checkStubVolumeLists();
            System.out.println("PARSE PASS");
            return;
        }
        File directory = new File(args[0]);
        if (args.length == 2 && args[1].equals("recovery")) {
            checkRecovery(directory);
            System.out.println("RECOVERY PASS");
            return;
        }
        if (args.length == 2) {
            try (Rs4aVolumeState ignored = new Rs4aVolumeState(directory)) {
                throw new AssertionError("Concurrent session acquired the lock");
            } catch (java.io.IOException expected) {
                if (!expected.getMessage().contains("Another simulated disk session")) throw expected;
            }
            return;
        }
        String first;
        String testUuid = "00000000-0000-0000-0000-000000000001";
        if (!"stub:1".equals(Rs4aVolume.findStubVolume(
                Arrays.asList("stub:1 mounted " + testUuid), testUuid, "stub:1")))
            throw new AssertionError("Recorded stub not found");
        try {
            Rs4aVolume.findStubVolume(Arrays.asList("stub:1 mounted " + testUuid,
                    "stub:2 mounted " + testUuid), testUuid, "stub:1");
            throw new AssertionError("Duplicate stub volumes were accepted");
        } catch (java.io.IOException expected) {
            if (!expected.getMessage().contains("Multiple stub volumes")) throw expected;
        }
        System.out.println("Checking UUID and lock");
        try (Rs4aVolumeState state = new Rs4aVolumeState(directory)) {
            System.out.println("Checking write guard");
            checkGuard(directory);
            System.out.println("Checking mount cleanup");
            checkCleanup(directory);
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

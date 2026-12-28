// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang
public final class Rs4aVolumeApiTest {
    public static class Legacy {
        public String createStubVolume(String source, String mount, String type, String uuid, String label) {
            if (!source.equals(mount) || !type.equals("fuse") || !label.equals("Windows")) throw new AssertionError();
            return uuid;
        }
    }
    public static class Modern extends Legacy {
        public String createStubVolume(String source, String mount, String type, String uuid, String label, int flags) {
            if (flags != 72) throw new AssertionError();
            return "modern:" + super.createStubVolume(source, mount, type, uuid, label);
        }
    }
    public static class Broken extends Modern {
        @Override public String createStubVolume(String a, String b, String c, String d, String e, int f) {
            throw new IllegalStateException("vold failed");
        }
    }
    public static void main(String[] args) throws Exception {
        if (!"uuid".equals(Rs4aVolume.createStubVolume(Rs4aVolume.stubVolumeCreator(Legacy.class), new Legacy(), "/storage/test", "uuid"))) throw new AssertionError();
        if (!"modern:uuid".equals(Rs4aVolume.createStubVolume(Rs4aVolume.stubVolumeCreator(Modern.class), new Modern(), "/storage/test", "uuid"))) throw new AssertionError();
        try {
            Rs4aVolume.createStubVolume(Rs4aVolume.stubVolumeCreator(Broken.class), new Broken(), "/storage/test", "uuid");
            throw new AssertionError("Invocation failure must not fall back to legacy API");
        } catch (java.lang.reflect.InvocationTargetException expected) {
            if (!(expected.getCause() instanceof IllegalStateException)) throw expected;
        }
        System.out.println("StubVolume API compatibility passed");
    }
}

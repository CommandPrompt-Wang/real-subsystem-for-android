// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

import android.media.AudioAttributes;
import android.media.AudioFormat;
import android.media.AudioManager;
import android.media.AudioTrack;

// Optional shell-only test fixture. No APK, microphone or system volume changes.
public final class AudioTestTone {
    public static void main(String[] args) throws Exception {
        int seconds = args.length == 0 ? 6 : Integer.parseInt(args[0]);
        final long deadline = android.os.SystemClock.elapsedRealtime() + seconds * 1000L;
        AudioAttributes attributes = new AudioAttributes.Builder()
                .setUsage(AudioAttributes.USAGE_MEDIA).setContentType(AudioAttributes.CONTENT_TYPE_MUSIC)
                .setAllowedCapturePolicy(AudioAttributes.ALLOW_CAPTURE_BY_ALL).build();
        AudioFormat format = new AudioFormat.Builder().setSampleRate(48000)
                .setChannelMask(AudioFormat.CHANNEL_OUT_STEREO).setEncoding(AudioFormat.ENCODING_PCM_16BIT).build();
        AudioTrack track = new AudioTrack(attributes, format, 19200, AudioTrack.MODE_STREAM, AudioManager.AUDIO_SESSION_ID_GENERATE);
        short[] data = new short[960];
        try {
            track.play();
            for (int block = 0; block < seconds * 100; ++block) {
                for (int i = 0; i < 480; ++i) {
                    short sample = (short) (Math.sin((block * 480L + i) * 2 * Math.PI * 440 / 48000) * 2048);
                    data[i * 2] = sample;
                    data[i * 2 + 1] = sample;
                }
                int offset = 0;
                while (offset < data.length && android.os.SystemClock.elapsedRealtime() < deadline) {
                    int written = track.write(data, offset, data.length - offset, AudioTrack.WRITE_NON_BLOCKING);
                    if (written < 0) throw new IllegalStateException("AudioTrack write failed: " + written);
                    offset += written;
                    if (written == 0) Thread.sleep(5);
                }
                if (android.os.SystemClock.elapsedRealtime() >= deadline) break;
            }
        } finally {
            track.pause();
            track.flush();
            track.release();
        }
        // Some vendor AudioTrack helpers block VM shutdown even after release.
        android.os.Process.killProcess(android.os.Process.myPid());
    }
}

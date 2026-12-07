package transport

import (
	"bytes"
	"errors"
	"io"
	"net"
	"testing"
	"time"
)

func TestReadMessageResumesAfterTimeout(t *testing.T) {
	frame := []byte{0, 0, 0, 5, 'h', 'e', 'l', 'l', 'o'}
	for _, tc := range []struct {
		name       string
		split      int
		writeReply bool
	}{
		{"partial header", 2, false},
		{"partial header with reply", 2, true},
		{"partial body", 6, false},
	} {
		t.Run(tc.name, func(t *testing.T) {
			server, client := net.Pipe()
			defer server.Close()
			defer client.Close()
			continuation := make(chan struct{})
			done := make(chan error, 1)
			go func() {
				if _, err := client.Write(frame[:tc.split]); err != nil {
					done <- err
					return
				}

				if tc.writeReply {
					reply := make([]byte, 5)
					if _, err := io.ReadFull(client, reply); err != nil {
						done <- err
						return
					}
					if !bytes.Equal(reply, []byte{0, 0, 0, 1, 'x'}) {
						done <- errors.New("unexpected reply")
						return
					}
				}
				<-continuation
				if _, err := client.Write(frame[tc.split:]); err != nil {
					done <- err
					return
				}
				_, err := client.Write(frame)
				done <- err
			}()
			fc := NewFramedConn(server)
			if err := server.SetReadDeadline(time.Now().Add(50 * time.Millisecond)); err != nil {
				t.Fatal(err)
			}
			_, err := fc.ReadMessage()
			var netErr net.Error
			if !errors.As(err, &netErr) || !netErr.Timeout() {
				t.Fatalf("first read: expected timeout, got %v", err)
			}
			if tc.writeReply {
				if err := fc.WriteMessage([]byte{'x'}); err != nil {
					t.Fatal(err)
				}
			}
			if err := server.SetReadDeadline(time.Now().Add(time.Second)); err != nil {
				t.Fatal(err)
			}
			close(continuation)
			got, err := fc.ReadMessage()
			if err != nil {
				t.Fatalf("resumed read: %v", err)
			}
			if !bytes.Equal(got, []byte("hello")) {
				t.Fatalf("resumed read = %q, want hello", got)
			}
			got, err = fc.ReadMessage()
			if err != nil || !bytes.Equal(got, []byte("hello")) {
				t.Fatalf("next read = %q, %v; want hello", got, err)
			}
			if err := <-done; err != nil {
				t.Fatal(err)
			}
		})
	}
}

type shortFrameWriter struct {
	calls   int
	shortAt int
}

func (w *shortFrameWriter) Write(p []byte) (int, error) {
	w.calls++
	if w.calls == w.shortAt {
		return len(p) - 1, nil
	}
	return len(p), nil
}

func TestWriteMessageRejectsShortWrites(t *testing.T) {
	for _, shortAt := range []int{1, 2} {
		w := &shortFrameWriter{shortAt: shortAt}
		f := &FramedConn{w: w}
		if err := f.WriteMessage([]byte("hello")); !errors.Is(err, io.ErrShortWrite) {
			t.Fatalf("short write at call %d: got %v", shortAt, err)
		}
		if w.calls != shortAt {
			t.Fatalf("short write at call %d: got %d calls", shortAt, w.calls)
		}
	}
}

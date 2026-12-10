package vfs

import (
	"errors"
	"io/fs"
	"path/filepath"
	"strings"
)

// posixLinkTarget converts a client supplied relative link target into the POSIX
// target stored on disk. linkPath is the link's path relative to the export root.
// Targets that leave the export lexically are rejected.
func posixLinkTarget(point ReparsePoint, linkPath string) (string, error) {
	t := point.Target
	if t == "" || strings.ContainsRune(t, 0) || strings.Contains(t, ":") {
		return "", fs.ErrInvalid
	}
	if !point.Relative || strings.HasPrefix(t, `\`) || strings.HasPrefix(t, "/") {
		return "", errors.ErrUnsupported
	}
	depth := 0
	if dir := filepath.ToSlash(filepath.Dir(linkPath)); dir != "." {
		depth = len(strings.Split(dir, "/"))
	}
	var parts []string
	for _, part := range strings.Split(strings.ReplaceAll(t, `\`, "/"), "/") {
		switch part {
		case "", ".":
			continue
		case "..":
			if depth == 0 {
				return "", ErrLinkEscape
			}
			depth--
		default:
			depth++
		}
		parts = append(parts, part)
	}
	if len(parts) == 0 {
		return "", fs.ErrInvalid
	}
	return strings.Join(parts, "/"), nil
}

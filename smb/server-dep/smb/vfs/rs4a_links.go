package vfs

import (
	"errors"
	"fmt"
	"io/fs"
	"os"
	"path"
	"path/filepath"
	"strings"
)

// Absolute target interpretation: a target is resolved against the export root,
// so an absolute link only resolves when the export covers the filesystem root.
var (
	ErrLinkLoop   = fmt.Errorf("vfs: symbolic link loop: %w", fs.ErrInvalid)
	ErrLinkEscape = fmt.Errorf("vfs: symbolic link escapes the export: %w", fs.ErrPermission)
)

const maxLinkExpansions = 40

// linkResolver expands every symlink in a path and reports the resulting path
// relative to the export root. The result contains no symlinks and never
// starts with "..", so callers can hand it back to os.Root.
type linkResolver struct {
	root     *os.Root
	rootPath string
}

func newLinkResolver(root *os.Root, rootPath string) *linkResolver {
	abs, err := filepath.Abs(rootPath)
	if err == nil {
		rootPath = abs
	}
	// An export opened through a link (for example /sdcard) also owns the
	// absolute targets that name its canonical path.
	if canonical, err := filepath.EvalSymlinks(rootPath); err == nil {
		rootPath = canonical
	}
	return &linkResolver{root: root, rootPath: rootPath}
}

// resolve expands links in name, which must already be a clean path relative to
// the export root. A missing final component is returned as-is so that callers
// can create it; missing intermediate components report fs.ErrNotExist.
func (r *linkResolver) resolve(name string) (string, error) {
	current := ""
	queue := strings.Split(filepath.ToSlash(name), "/")
	expanded := 0
	seen := make(map[string]bool)

	for len(queue) > 0 {
		part := queue[0]
		queue = queue[1:]
		switch part {
		case "", ".":
			continue
		case "..":
			if current == "" {
				return "", ErrLinkEscape
			}
			current = path.Dir(current)
			if current == "." {
				current = ""
			}
			continue
		}

		next := part
		if current != "" {
			next = current + "/" + part
		}
		info, err := r.root.Lstat(next)
		if err != nil {
			if errors.Is(err, fs.ErrNotExist) && len(queue) == 0 {
				return next, nil
			}
			return "", err
		}
		if info.Mode()&fs.ModeSymlink == 0 {
			current = next
			continue
		}
		if seen[next] {
			return "", ErrLinkLoop
		}
		seen[next] = true
		expanded++
		if expanded > maxLinkExpansions {
			return "", ErrLinkLoop
		}
		target, err := r.root.Readlink(next)
		if err != nil {
			return "", err
		}
		absolute, parts, err := r.targetParts(target)
		if err != nil {
			return "", err
		}
		if absolute {
			current = ""
		}
		queue = append(parts, queue...)
	}
	return current, nil
}

func (r *linkResolver) targetParts(target string) (bool, []string, error) {
	if target == "" {
		return false, nil, fs.ErrNotExist
	}
	absolute := strings.HasPrefix(target, "/") || filepath.VolumeName(target) != ""
	if !absolute {
		if filepath.Separator == '\\' {
			target = filepath.ToSlash(target)
		}
		return false, strings.Split(target, "/"), nil
	}
	resolved := target
	if filepath.VolumeName(target) == "" {
		resolved = filepath.FromSlash(target)
	}
	if canonical, err := filepath.EvalSymlinks(resolved); err == nil {
		resolved = canonical
	}
	rel, err := filepath.Rel(r.rootPath, resolved)
	if err != nil {
		return false, nil, ErrLinkEscape
	}
	rel = filepath.ToSlash(rel)
	if rel == ".." || strings.HasPrefix(rel, "../") {
		return false, nil, ErrLinkEscape
	}
	if rel == "." {
		return true, nil, nil
	}
	return true, strings.Split(rel, "/"), nil
}

// entryInfo follows the link target for normal file information but preserves
// the link target separately for SMB clients that open the reparse point itself.
func (r *linkResolver) entryInfo(dir, name string) (FileInfo, bool, error) {
	full := name
	if dir != "" {
		full = dir + "/" + name
	}
	linkInfo, err := r.root.Lstat(full)
	if err != nil {
		return FileInfo{}, false, err
	}
	if linkInfo.Mode()&fs.ModeSymlink == 0 {
		info, err := r.root.Stat(full)
		if err != nil {
			return FileInfo{}, false, err
		}
		return statToFileInfo(name, info), true, nil
	}

	target, err := r.root.Readlink(full)
	if err != nil {
		return FileInfo{}, false, err
	}
	resolved, resolveErr := r.resolve(full)
	point := ReparsePoint{Target: strings.ReplaceAll(filepath.ToSlash(target), "/", `\`)}
	if !strings.HasPrefix(target, "/") && filepath.VolumeName(target) == "" {
		point.Relative = true
	} else if resolveErr == nil {
		parent := filepath.FromSlash(path.Dir(full))
		if path.Dir(full) == "." {
			parent = "."
		}
		relative, err := filepath.Rel(parent, filepath.FromSlash(resolved))
		if err != nil {
			return FileInfo{}, false, err
		}
		point.Target = strings.ReplaceAll(filepath.ToSlash(relative), "/", `\`)
		point.Relative = true
	}

	info := statToFileInfo(name, linkInfo)
	validTarget := resolveErr == nil
	if validTarget {
		targetInfo, err := r.root.Stat(r.rootName(resolved))
		if err != nil {
			validTarget = false
		} else {
			info = statToFileInfo(name, targetInfo)
		}
	}
	info.IsReparsePoint = true
	info.ReparsePoint = point
	return info, validTarget, nil
}

func (r *linkResolver) reparseEntry(name string) (FileInfo, bool, error) {
	name = filepath.ToSlash(name)
	parent := path.Dir(name)
	resolvedParent, err := r.resolve(parent)
	if err != nil {
		return FileInfo{}, false, err
	}
	return r.entryInfo(resolvedParent, path.Base(name))
}

func (r *linkResolver) rootName(resolved string) string {
	if resolved == "" {
		return "."
	}
	return resolved
}

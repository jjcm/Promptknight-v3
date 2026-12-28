package pkpatch

import (
	"encoding/json"
	"errors"
	"fmt"
	"io/fs"
	"os"
	"path/filepath"
	"sort"
	"strings"
)

type File struct {
	Name string `json:"path"`
	Size int64  `json:"bytes"`
	SHA  string `json:"sha256"`
	Run  bool   `json:"executable,omitempty"`
}
type Tree []File

func (t Tree) ID() string {
	raw, _ := json.Marshal(t)
	return hash(raw)
}
func (t Tree) ByPath() map[string]File {
	result := make(map[string]File, len(t))
	for _, entry := range t {
		result[entry.Name] = entry
	}
	return result
}
func clean(name string) bool {
	if !fs.ValidPath(name) || name == "." || len(name) > 1024 || strings.ContainsAny(name, "\\:\x00\n\r\t") {
		return false
	}
	for _, s := range strings.Split(name, "/") {
		if len(s) > 255 || strings.Trim(s, " .") != s && s != ".binariesdir" || strings.EqualFold(s, "saved") {
			return false
		}
	}
	return true
}
func (t Tree) size() (int64, error) {
	if len(t) == 0 || len(t) > 4096 {
		return 0, ErrData
	}
	var size int64
	paths := map[string]bool{}
	for i, f := range t {
		lower := strings.ToLower(f.Name)
		if !clean(f.Name) || paths[lower] || !digestRE.MatchString(f.SHA) || f.Size < 0 || f.Size > MaxBytes-size ||
			i > 0 && f.Name <= t[i-1].Name {
			return 0, ErrData
		}
		paths[lower] = true
		size += f.Size
	}
	return size, nil
}

func Inventory(dir string) (Tree, error) {
	var listing Tree
	err := filepath.WalkDir(dir, func(path string, entry fs.DirEntry, err error) error {
		if err != nil {
			return err
		}
		if entry.IsDir() {
			return nil
		}
		info, e := entry.Info()
		if e != nil {
			return e
		}
		if !info.Mode().IsRegular() || info.Mode()&(os.ModeSetuid|os.ModeSetgid) != 0 {
			return fmt.Errorf("%w: unsupported link or device at %s", ErrBase, entry.Name())
		}
		if entry.Name() == ".DS_Store" {
			return nil
		}
		rel, e := filepath.Rel(dir, path)
		if e != nil {
			return e
		}
		rel = filepath.ToSlash(rel)
		if !clean(rel) {
			return fmt.Errorf("%w: unexpected file %s", ErrBase, rel)
		}
		sha, n, e := FileDigest(path)
		if e != nil {
			return e
		}
		listing = append(listing, File{rel, n, sha, info.Mode().Perm()&0111 != 0})
		return nil
	})
	if err != nil {
		return nil, err
	}
	sort.Slice(listing, func(i, j int) bool { return listing[i].Name < listing[j].Name })
	if _, err = listing.size(); err != nil {
		return nil, err
	}
	return listing, nil
}

func CheckTree(dir, expected string) error {
	t, err := Inventory(dir)
	if err != nil {
		return err
	}
	if t.ID() != expected {
		return ErrBase
	}
	return nil
}

func openSource(root *os.Root, name string) (*os.File, error) {
	f, e := root.Open(name)
	if e != nil {
		if errors.Is(e, os.ErrNotExist) {
			return nil, nil
		}
		return nil, e
	}
	stat, e := f.Stat()
	if e != nil || !stat.Mode().IsRegular() {
		f.Close()
		return nil, ErrBase
	}
	return f, nil
}

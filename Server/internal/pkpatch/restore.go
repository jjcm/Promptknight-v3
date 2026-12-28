package pkpatch

import (
	"bufio"
	"bytes"
	"compress/gzip"
	"crypto/sha256"
	"encoding/binary"
	"encoding/hex"
	"io"
	"os"
	"path/filepath"
)

type decoder struct {
	data            *bufio.Reader
	buffer, scratch []byte
}

func (d *decoder) restoreFile(src, dst *os.Root, item File) error {
	if err := dst.MkdirAll(filepath.Dir(item.Name), 0755); err != nil {
		return err
	}
	perm := os.FileMode(0644)
	if item.Run {
		perm = 0755
	}
	out, err := dst.OpenFile(item.Name, os.O_WRONLY|os.O_CREATE|os.O_EXCL, perm)
	if err != nil {
		return err
	}
	defer out.Close()
	if err = out.Chmod(perm); err != nil {
		return err
	}
	input, err := openSource(src, item.Name)
	if err != nil {
		return err
	}
	var oldSize int64
	if input != nil {
		defer input.Close()
		fi, err := input.Stat()
		if err != nil {
			return err
		}
		oldSize = fi.Size()
	}
	hash := sha256.New()
	stream := io.MultiWriter(out, hash)
	for left := item.Size; left > 0; {
		mode, err := d.data.ReadByte()
		if err != nil || mode < opLiteral || mode > opDiff {
			return ErrData
		}
		count, err := binary.ReadUvarint(d.data)
		if err != nil || count == 0 || count > uint64(left) {
			return ErrData
		}
		left -= int64(count)
		var offset int64
		if mode != opLiteral {
			n, err := binary.ReadUvarint(d.data)
			if err != nil || input == nil || n > uint64(oldSize) || count > uint64(oldSize)-n {
				return ErrData
			}
			offset = int64(n)
		}
		for count > 0 {
			n := min(int(count), len(d.buffer))
			b := d.buffer[:n]
			if mode != opLiteral {
				if _, err = input.ReadAt(b, offset); err != nil {
					return err
				}
				offset += int64(n)
			}
			if mode != opCopy {
				payload := b
				if mode == opDiff {
					payload = d.scratch[:n]
				}
				if _, err = io.ReadFull(d.data, payload); err != nil {
					return err
				}
				if mode == opDiff {
					for i, v := range payload {
						b[i] += v
					}
				}
			}
			if _, err = stream.Write(b); err != nil {
				return err
			}
			count -= uint64(n)
		}
	}
	if item.SHA != hex.EncodeToString(hash.Sum(nil)) {
		return ErrData
	}
	if err = out.Sync(); err != nil {
		return err
	}
	return out.Close()
}

// Restore does not modify the live installation. The caller verifies the
// signed manifest first. dst must be a fresh, empty sibling directory.
func Restore(src, dst, delta string, m Manifest) error {
	if !m.Valid() {
		return ErrData
	}
	f, err := os.Open(delta)
	if err != nil {
		return err
	}
	defer f.Close()
	sum, n, err := Digest(io.LimitReader(f, m.Bytes+1))
	if err != nil || n != m.Bytes || sum != m.SHA {
		return ErrData
	}
	if _, err = f.Seek(0, io.SeekStart); err != nil {
		return err
	}
	if err = CheckTree(src, m.Base); err != nil {
		return err
	}
	root, err := os.OpenRoot(src)
	if err != nil {
		return err
	}
	defer root.Close()
	if info, err := os.Lstat(dst); err != nil || !info.IsDir() {
		return ErrData
	}
	if entries, err := os.ReadDir(dst); err != nil || len(entries) != 0 {
		return ErrData
	}
	target, err := os.OpenRoot(dst)
	if err != nil {
		return err
	}
	defer target.Close()
	z, err := gzip.NewReader(f)
	if err != nil {
		return ErrData
	}
	defer z.Close()
	var start [12]byte
	if _, err = io.ReadFull(z, start[:]); err != nil || !bytes.Equal(start[:8], []byte(magic)) {
		return ErrData
	}
	length := binary.LittleEndian.Uint32(start[8:])
	if length == 0 || length > maxTable {
		return ErrData
	}
	table := make([]byte, length)
	if _, err := io.ReadFull(z, table); err != nil {
		return ErrData
	}
	var items Tree
	if strict(table, &items) != nil || items.ID() != m.Target {
		return ErrData
	}
	size, err := items.size()
	if err != nil || size != m.Installed {
		return ErrData
	}
	d := decoder{bufio.NewReaderSize(z, 65536), make([]byte, 256<<10), make([]byte, 256<<10)}
	for _, item := range items {
		if err = d.restoreFile(root, target, item); err != nil {
			return err
		}
	}
	if _, err = d.data.ReadByte(); err != io.EOF {
		return ErrData
	}
	return CheckTree(dst, m.Target)
}

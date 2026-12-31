package pkpatch

import (
	"bytes"
	"compress/gzip"
	"encoding/binary"
	"encoding/json"
	"fmt"
	"io"
	"os"
	"path/filepath"
)

const (
	opLiteral = 1
	opCopy    = 2
	opDiff    = 3
	magic     = "PKDELTA1"
	maxTable  = 4 << 20
)

// Publisher-only working set. Index the old file sparsely and roll one byte
// at a time through changed areas. Comparison is always on the actual bytes.
// This recognizes containers whose payload moved by an unaligned amount.
const window = 64
const base uint64 = 257

func roll(data []byte) uint64 {
	var v uint64
	for _, b := range data {
		v = v*base + uint64(b)
	}
	return v
}
func slot(h uint64, mask int) int {
	return int((h^(h>>31))*0x9e3779b97f4a7c15>>32) & mask
}

type encoder struct {
	w                         io.Writer
	err                       error
	literal, copy, difference int64
}

func (e *encoder) write(b []byte) {
	if e.err != nil {
		return
	}
	_, e.err = e.w.Write(b)
}
func (e *encoder) op(code uint8, n, at int) {
	if n == 0 {
		return
	}
	var buf [21]byte
	buf[0] = code
	k := 1 + binary.PutUvarint(buf[1:], uint64(n))
	if code != opLiteral {
		k += binary.PutUvarint(buf[k:], uint64(at))
	}
	e.write(buf[:k])
	switch code {
	case opCopy:
		e.copy += int64(n)
	case opDiff:
		e.difference += int64(n)
	case opLiteral:
		e.literal += int64(n)
	}
}

// Residuals compress well for code and relocation tables where scattered
// pointers change inside long stretches of nearly identical instructions.
func (e *encoder) gap(old, next []byte, lo, hi, previous, following int) {
	if hi <= lo {
		return
	}
	accuracy := 0
	winning := 0
	n := hi - lo
	step := max(1, n/256)
	samples := (n + step - 1) / step
	for _, delta := range []int{0, previous, following} {
		if lo+delta < 0 || hi+delta > len(old) {
			continue
		}
		matches := 0
		for j := lo; j < hi; j += step {
			if next[j] == old[j+delta] {
				matches++
			}
		}
		if matches > accuracy {
			accuracy = matches
			winning = delta
		}
	}
	if accuracy*100 < samples*24 {
		e.op(opLiteral, n, 0)
		e.write(next[lo:hi])
		return
	}
	e.op(opDiff, n, lo+winning)
	temp := make([]byte, min(n, 65536))
	for j := lo; j < hi; {
		piece := temp[:min(hi-j, len(temp))]
		for k := range piece {
			piece[k] = next[j+k] - old[j+winning+k]
		}
		e.write(piece)
		j += len(piece)
	}
}

func (e *encoder) file(old, next []byte) {
	pos := 0
	for pos < len(old) && pos < len(next) && old[pos] == next[pos] {
		pos++
	}
	e.op(opCopy, pos, 0)
	if pos == len(next) {
		return
	}
	if len(old) < window || len(next)-pos < window {
		e.gap(old, next, pos, len(next), 0, 0)
		return
	}
	stride := 256
	if len(old) > 32<<20 {
		stride = 1024
	}
	slots := 1024
	for slots < (len(old)/stride)*5 && slots < 1<<23 {
		slots *= 2
	}
	table := make([]uint32, slots)
	for k := 0; k+window <= len(old); k += stride {
		h := roll(old[k : k+window])
		table[slot(h, slots-1)] = uint32(k/stride) + 1
	}
	power := uint64(1)
	for range window {
		power *= base
	}
	previous := 0
	for i := pos; i+window <= len(next); {
		h := roll(next[i : i+window])
		for {
			match := table[slot(h, slots-1)]
			if match != 0 {
				a := int(match-1) * stride
				if bytes.Equal(old[a:a+window], next[i:i+window]) {
					start, from := i, a
					for start > pos && from > 0 && next[start-1] == old[from-1] {
						start--
						from--
					}
					end := i + window
					for end < len(next) && end+from-start < len(old) && next[end] == old[end+from-start] {
						end++
					}
					e.gap(old, next, pos, start, previous, from-start)
					e.op(opCopy, end-start, from)
					previous = from - start
					i = end
					pos = end
					break
				}
			}
			if i+window == len(next) {
				e.gap(old, next, pos, len(next), previous, len(old)-len(next))
				return
			}
			h = h*base + uint64(next[i+window]) - uint64(next[i])*power
			i++
		}
	}
	e.gap(old, next, pos, len(next), previous, len(old)-len(next))
}

type Stats struct{ Copied, Residual, Literal int64 }

// Build creates a binary patch for uncompressed application trees. Only the
// publisher loads large old/new files into RAM. Players use streaming restore.
func Build(src, dst, output string, m Manifest) (Manifest, Stats, error) {
	return build(src, dst, output, m, 5)
}

// BuildDirect spends more CPU on the publisher to keep a one-step download
// smaller than the original chain, even after a very small signing update.
// Readers still receive the same gzip format and verify the same file tree.
func BuildDirect(src, dst, output string, m Manifest) (Manifest, Stats, error) {
	return build(src, dst, output, m, gzip.BestCompression)
}

func build(src, dst, output string, m Manifest, level int) (Manifest, Stats, error) {
	var stats Stats
	from, err := Inventory(src)
	if err != nil {
		return m, stats, err
	}
	to, err := Inventory(dst)
	if err != nil {
		return m, stats, err
	}
	raw, err := json.Marshal(to)
	if err != nil || len(raw) > maxTable {
		return m, stats, ErrData
	}
	out, err := os.OpenFile(output, os.O_WRONLY|os.O_CREATE|os.O_EXCL, 0600)
	if err != nil {
		return m, stats, err
	}
	done := false
	defer func() {
		out.Close()
		if !done {
			os.Remove(output)
		}
	}()
	gz, err := gzip.NewWriterLevel(out, level)
	if err != nil {
		return m, stats, err
	}
	enc := encoder{w: gz}
	enc.write([]byte(magic))
	enc.write(binary.LittleEndian.AppendUint32(nil, uint32(len(raw))))
	enc.write(raw)
	lookup := from.ByPath()
	for _, f := range to {
		baseFile, present := lookup[f.Name]
		if present && baseFile.SHA == f.SHA {
			enc.op(opCopy, int(f.Size), 0)
		} else {
			var old []byte
			if present {
				old, err = os.ReadFile(filepath.Join(src, f.Name))
				if err != nil {
					return m, stats, err
				}
			}
			next, err := os.ReadFile(filepath.Join(dst, f.Name))
			if err != nil {
				return m, stats, err
			}
			enc.file(old, next)
		}
		if enc.err != nil {
			return m, stats, enc.err
		}
	}
	if err = gz.Close(); err != nil {
		return m, stats, err
	}
	if err = out.Close(); err != nil {
		return m, stats, err
	}
	m.Format = format
	m.Base, m.Target = from.ID(), to.ID()
	m.Installed, _ = to.size()
	m.SHA, m.Bytes, err = FileDigest(output)
	if err != nil {
		return m, stats, err
	}
	stats = Stats{enc.copy, enc.difference, enc.literal}
	if !m.Valid() || stats.Copied+stats.Residual+stats.Literal != m.Installed {
		return m, stats, fmt.Errorf("%w: check versions, platform and size", ErrData)
	}
	done = true
	return m, stats, nil
}

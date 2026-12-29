package pkpatch

import (
	"context"
	"crypto/ed25519"
	"errors"
	"fmt"
	"io"
	"net/http"
	"os"
	"path/filepath"
	"runtime"
	"strconv"
	"time"
)

// A signed release that failed its lobby check stays out of the automatic
// download path, even after the next restart.
var ErrRollback = errors.New("previous launch failed")

// The patch host is fixed in the player. No update can supply a URL, a
// download path, a command to run, or a new trust anchor.
type Client struct {
	Origin, Platform, From, Cache string
	Key                           ed25519.PublicKey
	Web                           *http.Client
	Report                        func(phase string, m Manifest, done int64)
}

func (c Client) report(phase string, m Manifest, n int64) {
	if c.Report != nil {
		c.Report(phase, m, n)
	}
}
func (c Client) Delta(m Manifest) string { return filepath.Join(c.Cache, m.SHA+".pkd") }
func (c Client) get(ctx context.Context, digest string, offset int64) (*http.Response, error) {
	u := c.Origin + "/v1/updates/" + c.Platform + "/" + c.From
	if digest != "" {
		u += "/" + digest
	}
	req, err := http.NewRequestWithContext(ctx, http.MethodGet, u, nil)
	if err != nil {
		return nil, err
	}
	req.Header.Set("Accept-Encoding", "identity")
	if offset > 0 {
		req.Header.Set("Range", fmt.Sprintf("bytes=%d-", offset))
		req.Header.Set("If-Range", strconv.Quote(digest))
	}
	return c.Web.Do(req)
}

func ReadRegular(name string, max int64) ([]byte, error) {
	info, err := os.Lstat(name)
	if err != nil {
		return nil, err
	}
	if !info.Mode().IsRegular() || info.Size() > max {
		return nil, ErrData
	}
	f, err := os.Open(name)
	if err != nil {
		return nil, err
	}
	defer f.Close()
	return io.ReadAll(io.LimitReader(f, max+1))
}

func Save(name string, contents []byte) error {
	f, err := os.CreateTemp(filepath.Dir(name), ".write-*")
	if err != nil {
		return err
	}
	defer os.Remove(f.Name())
	defer f.Close()
	if _, err = f.Write(contents); err != nil {
		return err
	}
	if err = f.Sync(); err != nil {
		return err
	}
	if err = f.Close(); err != nil {
		return err
	}
	return os.Rename(f.Name(), name)
}
func (c Client) RolledBack(m Manifest) bool {
	_, err := os.Lstat(filepath.Join(c.Cache, "failed-"+m.SHA))
	return !os.IsNotExist(err)
}

func (c Client) Ready() (Manifest, error) {
	data, err := ReadRegular(filepath.Join(c.Cache, "ready.json"), MaxIndex)
	if err != nil {
		return Manifest{}, err
	}
	m, err := VerifyWith(data, c.Platform, c.From, c.Key)
	if err != nil {
		return Manifest{}, err
	}
	if c.RolledBack(m) {
		return m, ErrRollback
	}
	return m, m.Check(c.Delta(m))
}
func (c Client) Stage(ctx context.Context) (Manifest, error) {
	if !Platform(c.Platform) || !Version(c.From) {
		return Manifest{}, ErrData
	}
	deadline, cancel := context.WithTimeout(ctx, 12*time.Second)
	defer cancel()
	resp, err := c.get(deadline, "", 0)
	if err != nil {
		return Manifest{}, err
	}
	defer resp.Body.Close()
	if resp.StatusCode == 204 {
		return Manifest{}, nil
	}
	if resp.StatusCode != 200 {
		return Manifest{}, fmt.Errorf("update server response %d", resp.StatusCode)
	}
	data, err := io.ReadAll(io.LimitReader(resp.Body, MaxIndex+1))
	if err != nil {
		return Manifest{}, err
	}
	m, err := VerifyWith(data, c.Platform, c.From, c.Key)
	if err != nil {
		return Manifest{}, err
	}
	if err = os.MkdirAll(c.Cache, 0700); err != nil {
		return Manifest{}, err
	}
	if c.RolledBack(m) {
		return m, ErrRollback
	}
	if err = m.Check(c.Delta(m)); err != nil {
		if err = c.download(ctx, m); err != nil {
			return Manifest{}, err
		}
	}
	if err = Save(filepath.Join(c.Cache, "ready.json"), data); err != nil {
		return Manifest{}, err
	}
	return m, nil
}

func (c Client) download(ctx context.Context, m Manifest) error {
	// Resume from a contiguous prefix of this exact content object. A
	// failed digest discards the partial so the next check can recover.
	name := c.Delta(m) + ".part"
	var offset int64
	if info, err := os.Lstat(name); err == nil {
		if !info.Mode().IsRegular() || (runtime.GOOS != "windows" && info.Mode().Perm()&0077 != 0) {
			return ErrData
		}
		offset = info.Size()
		if offset >= m.Bytes {
			if err = os.Remove(name); err != nil {
				return err
			}
			offset = 0
		}
	} else if !errors.Is(err, os.ErrNotExist) {
		return err
	}
	resp, err := c.get(ctx, m.SHA, offset)
	if err != nil {
		return err
	}
	defer resp.Body.Close()
	if resp.StatusCode == 200 && offset > 0 {
		if err = os.Remove(name); err != nil {
			return err
		}
		offset = 0
	}
	if (offset == 0 && resp.StatusCode != 200) || (offset > 0 && (resp.StatusCode != 206 ||
		resp.Header.Get("Content-Range") != fmt.Sprintf("bytes %d-%d/%d", offset, m.Bytes-1, m.Bytes))) ||
		(resp.ContentLength >= 0 && resp.ContentLength != m.Bytes-offset) {
		return errors.New("unexpected update download range")
	}
	flags := os.O_CREATE | os.O_EXCL | os.O_WRONLY
	if offset > 0 {
		flags = os.O_WRONLY | os.O_APPEND
	}
	f, err := os.OpenFile(name, flags, 0600)
	if err != nil {
		return err
	}
	defer f.Close()
	src := io.LimitReader(resp.Body, m.Bytes-offset+1)
	buf := make([]byte, 128<<10)
	last := time.Now()
	c.report("download", m, offset)
	for {
		n, readErr := src.Read(buf)
		if n > 0 {
			if _, err = f.Write(buf[:n]); err != nil {
				return err
			}
			offset += int64(n)
			if time.Since(last) > 200*time.Millisecond {
				c.report("download", m, offset)
				last = time.Now()
			}
		}
		if readErr == io.EOF {
			break
		}
		if readErr != nil {
			return readErr
		}
	}
	if offset != m.Bytes {
		return io.ErrUnexpectedEOF
	}
	if err = f.Sync(); err != nil {
		return err
	}
	if err = f.Close(); err != nil {
		return err
	}
	c.report("verify", m, offset)
	if err = m.Check(name); err != nil {
		os.Remove(name)
		return err
	}
	return os.Rename(name, c.Delta(m))
}

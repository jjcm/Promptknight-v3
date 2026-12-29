// Package pkpatch is the shared wire format for PromptKnight desktop updates.
// The game embeds the verifier. Only the offline publisher reads a signing key.
package pkpatch

import (
	"bytes"
	"crypto/ed25519"
	"crypto/sha256"
	"encoding/base64"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"os"
	"regexp"
	"strconv"
	"strings"
)

const MaxIndex = 16 << 10
const MaxBytes int64 = 12 << 30
const format = "PromptKnight/delta-1"

var (
	versionRE    = regexp.MustCompile(`^(0|[1-9][0-9]{0,6})\.(0|[1-9][0-9]{0,6})\.(0|[1-9][0-9]{0,6})$`)
	digestRE     = regexp.MustCompile(`^[0-9a-f]{64}$`)
	ErrData      = errors.New("invalid update package")
	ErrBase      = errors.New("installed game does not match this update")
	ErrSignature = errors.New("update could not be authenticated")
)

type Manifest struct {
	Format    string `json:"format"`
	Platform  string `json:"platform"`
	From      string `json:"from"`
	To        string `json:"to"`
	Base      string `json:"base"`
	Target    string `json:"target"`
	SHA       string `json:"sha256"`
	Bytes     int64  `json:"bytes"`
	Installed int64  `json:"installed"`
	Notarized bool   `json:"notarized"`
}
type Signed struct {
	Release   Manifest `json:"release"`
	Signature []byte   `json:"signature"`
}

func Platform(s string) bool { return s == "mac" || s == "linux" || s == "windows" }
func Version(s string) bool  { return versionRE.MatchString(s) }
func Newer(candidate, prev string) bool {
	if !Version(candidate) || !Version(prev) {
		return false
	}
	a, b := strings.Split(candidate, "."), strings.Split(prev, ".")
	for i, x := range a {
		m, _ := strconv.Atoi(x)
		n, _ := strconv.Atoi(b[i])
		if m != n {
			return m > n
		}
	}
	return false
}
func (m Manifest) Valid() bool {
	return m.Format == format && Platform(m.Platform) && Newer(m.To, m.From) &&
		digestRE.MatchString(m.Base) && digestRE.MatchString(m.Target) && digestRE.MatchString(m.SHA) &&
		m.Bytes > 0 && m.Bytes <= MaxBytes && m.Installed > 0 && m.Installed <= MaxBytes && (m.Platform == "mac" || !m.Notarized)
}

func (m Manifest) payload() []byte {
	raw, _ := json.Marshal(m)
	return raw
}
func Public() ed25519.PublicKey {
	key, err := base64.StdEncoding.DecodeString(trustedKey)
	if err != nil || len(key) != ed25519.PublicKeySize {
		panic("release key is missing")
	}
	return ed25519.PublicKey(key)
}

func (m Manifest) Sign(key ed25519.PrivateKey) ([]byte, error) {
	if !m.Valid() || len(key) != ed25519.PrivateKeySize {
		return nil, ErrData
	}
	return json.Marshal(Signed{m, ed25519.Sign(key, m.payload())})
}

func strict(raw []byte, dest any) error {
	dec := json.NewDecoder(bytes.NewReader(raw))
	dec.DisallowUnknownFields()
	if err := dec.Decode(dest); err != nil {
		return ErrData
	}
	if err := dec.Decode(new(any)); err != io.EOF {
		return ErrData
	}
	return nil
}

func Verify(raw []byte, platform, from string) (Manifest, error) {
	return VerifyWith(raw, platform, from, Public())
}
func VerifyWith(raw []byte, platform, from string, key ed25519.PublicKey) (Manifest, error) {
	var env Signed
	if len(raw) > MaxIndex || strict(raw, &env) != nil {
		return Manifest{}, ErrData
	}
	m := env.Release
	if !m.Valid() || m.Platform != platform || m.From != from || len(key) != ed25519.PublicKeySize ||
		!ed25519.Verify(key, m.payload(), env.Signature) {
		return Manifest{}, ErrSignature
	}
	return m, nil
}

func hash(raw []byte) string { return fmt.Sprintf("%x", sha256.Sum256(raw)) }
func Digest(r io.Reader) (string, int64, error) {
	h := sha256.New()
	n, err := io.Copy(h, r)
	return hex.EncodeToString(h.Sum(nil)), n, err
}

func FileDigest(path string) (string, int64, error) {
	f, e := os.Open(path)
	if e != nil {
		return "", 0, e
	}
	defer f.Close()
	return Digest(f)
}
func (m Manifest) Check(path string) error {
	digest, n, e := FileDigest(path)
	if e != nil {
		return e
	}
	if digest != m.SHA || n != m.Bytes {
		return ErrData
	}
	return nil
}

package main

import (
	"bytes"
	"context"
	"encoding/json"
	"io"
	"net/http"
	"os"
	"path/filepath"
	"promptknight/internal/pkpatch"
	"regexp"
	"strconv"
	"strings"
)

func (s *server) store(ctx context.Context, method, key string, data []byte, span string) (*http.Response, error) {
	req, e := http.NewRequestWithContext(ctx, method, s.cfg.Assets+"/"+key, bytes.NewReader(data))
	if e != nil {
		return nil, e
	}
	req.Header.Set("Authorization", "Bearer "+s.cfg.StoreKey)
	if span != "" {
		req.Header.Set("Range", span)
	}
	return s.client.Do(req)
}

type release struct {
	Version   string `json:"version"`
	SHA       string `json:"sha256"`
	Size      int64  `json:"bytes"`
	Notarized bool   `json:"notarized"`
}

var version = regexp.MustCompile(`^\d+\.\d+\.\d+$`)
var ranges = regexp.MustCompile(`^bytes=[0-9]{0,14}-[0-9]{0,14}$`)

// Each platform can be staged and promoted independently. All object names
// are derived from validated manifests and fixed server-owned extensions.
type distribution struct {
	platform, manifest, suffix, extension, mime string
}

var macBuild = distribution{"mac", "release.json", "Mac", ".zip", "application/zip"}
var windowsBuild = distribution{"windows", "release-windows.json", "Windows-x86_64", ".zip", "application/zip"}
var linuxBuild = distribution{"linux", "release-linux.json", "Linux-x86_64", ".tar.gz", "application/gzip"}

func (s *server) build(target distribution) (v release, available bool) {
	raw, e := os.ReadFile(filepath.Join(s.cfg.State, target.manifest))
	available = e == nil && json.Unmarshal(raw, &v) == nil && validID(v.SHA, 64) && version.MatchString(v.Version) && v.Size > 0
	return v, available
}
func (s *server) pipe(w http.ResponseWriter, r *http.Request, key, sha, contentType, name string, total int64) {
	etag := "\"" + sha + "\""
	span := r.Header.Get("Range")
	if r.Header.Get("If-None-Match") == etag {
		w.WriteHeader(304)
		return
	}
	if tag := r.Header.Get("If-Range"); tag != "" && tag != etag {
		span = ""
	}
	if span != "" && (!ranges.MatchString(span) || span == "bytes=-") {
		w.WriteHeader(416)
		return
	}
	resp, e := s.store(r.Context(), r.Method, key, nil, span)
	if e != nil {
		problem(w, 502, "Storage unavailable. Try again shortly.")
		return
	}
	defer resp.Body.Close()
	if resp.StatusCode == 416 {
		if total > 0 {
			w.Header().Set("Content-Range", "bytes */"+strconv.FormatInt(total, 10))
		}
		w.WriteHeader(416)
		return
	}
	if (resp.StatusCode != 200 && resp.StatusCode != 206) || (resp.StatusCode == 200 && total > 0 && resp.ContentLength != total) {
		problem(w, 502, "This asset is temporarily unavailable.")
		return
	}
	w.Header().Set("Accept-Ranges", "bytes")
	w.Header().Set("ETag", etag)
	w.Header().Set("Content-Type", contentType)
	w.Header().Set("X-Checksum-SHA256", sha)
	if name != "" {
		w.Header().Set("Content-Disposition", `attachment; filename="`+name+`"`)
	}
	if resp.ContentLength >= 0 {
		w.Header().Set("Content-Length", strconv.FormatInt(resp.ContentLength, 10))
	}
	if v := resp.Header.Get("Content-Range"); v != "" {
		w.Header().Set("Content-Range", v)
	}
	w.WriteHeader(resp.StatusCode)
	if r.Method != "HEAD" {
		_, _ = io.Copy(w, resp.Body)
	}
}
func (s *server) deliver(m *http.ServeMux) {
	s.updates(m, pkpatch.Public())
	m.HandleFunc("GET /v1/release", func(w http.ResponseWriter, r *http.Request) {
		mac, macOK := s.build(macBuild)
		linux, linuxOK := s.build(linuxBuild)
		windows, windowsOK := s.build(windowsBuild)
		info := obj{"available": macOK || linuxOK || windowsOK}
		if windowsOK {
			info["windows"] = obj{"version": windows.Version, "bytes": windows.Size, "sha256": windows.SHA}
			info["url"] = "/download/windows"
		}
		if linuxOK {
			info["linux"] = obj{"version": linux.Version, "bytes": linux.Size, "sha256": linux.SHA}
			info["url"] = "/download/linux"
		}
		if macOK {
			info["mac"], info["url"] = mac, "/download/mac"
		}
		ok(w, info)
	})
	for _, target := range []distribution{macBuild, linuxBuild, windowsBuild} {
		m.HandleFunc("GET /download/"+target.platform+".sha256", func(w http.ResponseWriter, r *http.Request) {
			v, available := s.build(target)
			if !available {
				problem(w, 503, "The next build is being prepared.")
				return
			}
			name := "PromptKnight-" + v.Version + "-" + target.suffix + target.extension
			body := v.SHA + "  " + name + "\n"
			w.Header().Set("Content-Type", "text/plain; charset=utf-8")
			w.Header().Set("Content-Disposition", `attachment; filename="`+name+`.sha256"`)
			w.Header().Set("Content-Length", strconv.Itoa(len(body)))
			if r.Method != "HEAD" {
				_, _ = io.WriteString(w, body)
			}
		})
		m.HandleFunc("GET /download/"+target.platform, func(w http.ResponseWriter, r *http.Request) {
			v, available := s.build(target)
			if !available {
				problem(w, 503, "The next build is being prepared.")
				return
			}
			if s.limit(w, "dl/"+addr(r), 160, 600) {
				return
			}
			name := "PromptKnight-" + v.Version + "-" + target.suffix + target.extension
			s.pipe(w, r, "release/"+v.SHA+target.extension, v.SHA, target.mime, name, v.Size)
		})
	}
	m.HandleFunc("GET /v1/skins/{id}/{kind}", s.signed(func(w http.ResponseWriter, r *http.Request, p player) {
		key, kind := r.PathValue("id"), r.PathValue("kind")
		var owner, asset, photo, state string
		if len(key) != 33 || !strings.HasPrefix(key, "p") || !validID(key[1:], 32) {
			problem(w, 404, "Skin unavailable.")
			return
		}
		if kind == "preview" {
			s.servePreview(w, r, p.ID, key)
			return
		}
		e := s.db.QueryRow("SELECT uid,bundle,portrait,ownership FROM skins WHERE id=? AND state='ready' AND ownership!='discarded'", key).Scan(&owner, &asset, &photo, &state)
		if e != nil || (!s.lobby.visible(p.ID, key) && owner != p.ID && state != "blended" && !s.canEnter(p.ID, key) && !s.previewing(p.ID, key) && !s.labSession(r, p)) {
			problem(w, 404, "Skin unavailable.")
			return
		}
		switch kind {
		case "skin":
			s.pipe(w, r, "skin/"+asset+".pns", asset, "application/octet-stream", key+".pns", 0)
		case "portrait":
			s.pipe(w, r, "portrait/"+photo+".png", photo, "image/png", "", 0)
		default:
			problem(w, 404, "Unknown asset.")
		}
	}))
}

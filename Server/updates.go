package main

import (
	"crypto/ed25519"
	"net/http"
	"path/filepath"

	"promptknight/internal/pkpatch"
)

// Look up adjacent steps first. A bad or partially staged direct patch must
// never block the existing route. A download started before a release can
// still fetch its original authenticated object by hash.
func (s *server) updateRoute(platform, from, object string, latest release, key ed25519.PublicKey) ([]byte, pkpatch.Manifest) {
	var best pkpatch.Manifest
	var index []byte
	var steps []pkpatch.Manifest
	var cost int64
	read := func(name, source string) ([]byte, pkpatch.Manifest) {
		data, err := pkpatch.ReadRegular(filepath.Join(s.cfg.State, name), pkpatch.MaxIndex)
		if err == nil {
			if m, e := pkpatch.VerifyWith(data, platform, source, key); e == nil &&
				!pkpatch.Newer(m.To, latest.Version) && (m.To != latest.Version || m.Notarized == latest.Notarized) {
				return data, m
			}
		}
		return nil, pkpatch.Manifest{}
	}
	for v := from; v != latest.Version && len(steps) < pkpatch.MaxSteps; {
		data, m := read("delta-"+platform+"-"+v+".json", v)
		if data == nil {
			break
		}
		steps = append(steps, m)
		cost += m.Bytes
		v = m.To
		if len(steps) == 1 {
			if object == m.SHA {
				return data, m
			}
			if object == "" {
				index, best = data, m
			}
			continue
		}
		direct, candidate := read("direct-"+platform+"-"+from+"-to-"+v+".json", from)
		if direct == nil || !candidate.Shortens(steps) {
			continue
		}
		if object == candidate.SHA {
			return direct, candidate
		}
		if object == "" && candidate.Bytes <= cost {
			index, best = direct, candidate
			cost = candidate.Bytes
		}
	}
	return index, best
}

// The public release pointer is the promotion barrier. Uploading an object or
// privately testing a manifest alone never announces a new build to players.
func (s *server) updates(mux *http.ServeMux, key ed25519.PublicKey) {
	handle := func(w http.ResponseWriter, r *http.Request) {
		platform, from, object := r.PathValue("platform"), r.PathValue("from"), r.PathValue("object")
		w.Header().Set("Cache-Control", "no-store")
		if !pkpatch.Platform(platform) || !pkpatch.Version(from) || object != "" && !validID(object, 64) {
			http.NotFound(w, r)
			return
		}
		target := macBuild
		if platform == "linux" {
			target = linuxBuild
		} else if platform == "windows" {
			target = windowsBuild
		}
		latest, ok := s.build(target)
		var data []byte
		var update pkpatch.Manifest
		if ok && pkpatch.Newer(latest.Version, from) {
			data, update = s.updateRoute(platform, from, object, latest, key)
		}
		if data == nil {
			if object != "" {
				http.NotFound(w, r)
			} else {
				w.WriteHeader(http.StatusNoContent)
			}
			return
		}
		if object == "" {
			w.Header().Set("Content-Type", "application/json")
			if r.Method != "HEAD" {
				_, _ = w.Write(data)
			}
			return
		}
		if object != update.SHA {
			http.NotFound(w, r)
			return
		}
		s.pipe(w, r, "release/"+object+".pkd", object, "application/octet-stream", "", update.Bytes)
	}
	mux.HandleFunc("GET /v1/updates/{platform}/{from}", handle)
	mux.HandleFunc("GET /v1/updates/{platform}/{from}/{object}", handle)
}

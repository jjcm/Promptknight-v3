package main

import (
	"crypto/ed25519"
	"net/http"
	"path/filepath"

	"promptknight/internal/pkpatch"
)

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
		}
		latest, ok := s.build(target)
		data, err := pkpatch.ReadRegular(filepath.Join(s.cfg.State, "delta-"+platform+"-"+from+".json"), pkpatch.MaxIndex)
		update, check := pkpatch.VerifyWith(data, platform, from, key)
		if !ok || err != nil || check != nil || pkpatch.Newer(update.To, latest.Version) ||
			update.To == latest.Version && target == macBuild && update.Notarized != latest.Notarized {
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

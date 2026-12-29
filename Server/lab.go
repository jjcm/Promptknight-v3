package main

import (
	"net/http"
	"strconv"
	"strings"
)

// Only game credentials belonging to the configured Motion Lab account can
// browse completed packages. This never adds an entry to draws or rounds.
func (s *server) labSession(r *http.Request, p player) bool {
	if p.ID == "" || p.ID != s.cfg.LabUser || !strings.HasPrefix(r.Header.Get("Authorization"), "Bearer ") {
		return false
	}
	var allowed bool
	err := s.db.QueryRowContext(r.Context(), "SELECT EXISTS(SELECT 1 FROM sessions WHERE hash=? AND uid=? AND kind='game' AND expires>?)", hash(sessionKey(r)), p.ID, s.sec()).Scan(&allowed)
	return err == nil && allowed
}

const labSize = 128

func (s *server) labSkins(w http.ResponseWriter, r *http.Request, p player) {
	w.Header().Set("Cache-Control", "private, no-store")
	w.Header().Set("Vary", "Authorization")
	if !s.labSession(r, p) {
		problem(w, 403, "Motion Lab is unavailable for this session.")
		return
	}
	var before int64
	if cursor := r.URL.Query().Get("before"); cursor != "" {
		n, err := strconv.ParseInt(cursor, 10, 64)
		if err != nil || n <= 0 {
			problem(w, 400, "Invalid catalog position.")
			return
		}
		before = n
	}
	// A stable cursor allows new skins to finish between requests without
	// duplicating or dropping an older model at a page boundary.
	rows, err := s.db.QueryContext(r.Context(), `SELECT seq,id,title,bundle,portrait FROM skins
    WHERE state='ready' AND length(bundle)=64 AND length(portrait)=64 AND (?1=0 OR seq<?1)
    ORDER BY seq DESC LIMIT ?2`, before, labSize+1)
	if err != nil {
		internal(w, err)
		return
	}
	defer rows.Close()
	items := []obj{}
	var last int64
	var next string
	for rows.Next() {
		if len(items) == labSize {
			next = strconv.FormatInt(last, 10)
			break
		}
		var key, title, bundle, photo string
		if err = rows.Scan(&last, &key, &title, &bundle, &photo); err != nil {
			internal(w, err)
			return
		}
		items = append(items, obj{"id": key, "title": title, "digest": bundle, "portrait": photo})
	}
	if err = rows.Err(); err != nil {
		internal(w, err)
		return
	}
	ok(w, obj{"skins": items, "next": next})
}

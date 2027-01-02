package main

import (
	"errors"
	"sync"
)

// The seat list is frozen at matchmaking. Resolve its art once per match
// instead of asking SQLite about 100 skins for each polling player. Do not
// cache account data, proofs, tickets, departure state or the human list.
type appearance struct {
	title, digest, portrait string
	crowns                  int
	rival                   *outfit
}

type manifestArt struct {
	sync.Mutex
	rows []appearance
}

func (l *lobby) artwork(match string) *manifestArt {
	l.Lock()
	defer l.Unlock()
	if m := l.matches[match]; m != nil {
		return m.art
	}
	return nil
}

func (s *server) describeSeats(id string, seats []seat, history bool) error {
	cached := s.lobby.artwork(id)
	large := cached != nil
	if !large {
		cached = &manifestArt{}
	}
	cached.Lock()
	defer cached.Unlock()
	if cached.rows == nil {
		rows := make([]appearance, len(seats))
		players := len(seats)
		for players > 0 && seats[players-1].Observer {
			players--
		}
		for i, entry := range seats {
			info := &rows[i]
			if !entry.Observer && (history || large) {
				// The host can only put an old rival in a spare bot slot.
				// Match the placement rule in ANightMode::Start. Avoid
				// shipping up to 100 unused custom models to every client.
				if !large || players+i < fullField-3 {
					rival, _, err := returning(s.db, entry.ID)
					if err != nil {
						return err
					}
					info.rival = rival
				}
				if err := s.db.QueryRow("SELECT count(*) FROM rounds WHERE uid=? AND skin=? AND rank=1", entry.ID, entry.Skin).Scan(&info.crowns); err != nil {
					return err
				}
			}
			if !stock[entry.Skin] {
				if err := s.db.QueryRow("SELECT title,bundle,portrait FROM skins WHERE id=? AND state='ready' AND ownership!='discarded'", entry.Skin).Scan(&info.title, &info.digest, &info.portrait); err != nil {
					return err
				}
			}
		}
		// Do not keep a partially resolved result if the database is busy.
		cached.rows = rows
	}
	if len(cached.rows) != len(seats) {
		return errors.New("reservation size changed")
	}
	for i, info := range cached.rows {
		rows := &seats[i]
		rows.Title, rows.Digest, rows.Portrait = info.title, info.digest, info.portrait
		if history {
			rows.Crowns, rows.Return = info.crowns, info.rival
		}
	}
	return nil
}

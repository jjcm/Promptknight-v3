package main

import (
	"context"
	"encoding/json"
	"net/http"
	"time"

	"github.com/coder/websocket"
)

// Packets travel via an outbound TLS connection on both ends. There is no
// remote IP/port field. The destination must be the host or one of its guests.
type peer struct {
	cancel context.CancelFunc
	send   chan []byte
}

func (l *lobby) socket(w http.ResponseWriter, r *http.Request) {
	if l.server.limit(w, "relay/"+addr(r), 2*fullField+16, 60) {
		return
	}
	ws, e := websocket.Accept(w, r, &websocket.AcceptOptions{CompressionMode: websocket.CompressionDisabled})
	if e != nil {
		return
	}
	defer ws.CloseNow()
	ws.SetReadLimit(2049)
	ctx, cancel := context.WithCancel(r.Context())
	defer cancel()
	start, end := context.WithTimeout(ctx, 6*time.Second)
	kind, payload, e := ws.Read(start)
	end()
	var auth struct {
		Match, Ticket string
		Slot          int
	}
	if e != nil || kind != websocket.MessageText || json.Unmarshal(payload, &auth) != nil {
		return
	}
	l.Lock()
	m := l.matches[auth.Match]
	if m == nil || m.closed != 0 || auth.Slot < 0 || auth.Slot >= len(m.seats) ||
		!equal(auth.Ticket, m.seats[auth.Slot].ticket) || m.seats[auth.Slot].left || m.peers[auth.Slot] != nil {
		l.Unlock()
		return
	}
	// A host receives one stream from each guest through a single connection.
	queueDepth, packetLimit, byteLimit := 192, 9000, 10<<20
	if auth.Slot == 0 && len(m.seats) > 8 {
		queueDepth = len(m.seats) * 24
		packetLimit = max(packetLimit, 180*len(m.seats))
		byteLimit = max(byteLimit, (192<<10)*len(m.seats))
	}
	self := &peer{send: make(chan []byte, queueDepth), cancel: cancel}
	m.peers[auth.Slot] = self
	m.seats[auth.Slot].lostAt = 0
	l.Unlock()
	defer func() {
		l.Lock()
		defer l.Unlock()
		if m.peers[auth.Slot] == self {
			delete(m.peers, auth.Slot)
			m.seats[auth.Slot].lostAt = l.server.sec()
		}
	}()
	if ws.Write(ctx, websocket.MessageText, []byte("ready")) != nil {
		return
	}
	go func() {
		defer cancel()
		ping := time.NewTicker(15 * time.Second)
		defer ping.Stop()
		for {
			select {
			case <-ctx.Done():
				return
			case <-ping.C:
				timeout, stop := context.WithTimeout(ctx, 8*time.Second)
				e := ws.Ping(timeout)
				stop()
				if e != nil {
					return
				}
			case data := <-self.send:
				timeout, stop := context.WithTimeout(ctx, 4*time.Second)
				e := ws.Write(timeout, websocket.MessageBinary, data)
				stop()
				if e != nil {
					return
				}
			}
		}
	}()
	epoch := time.Now()
	total, count := 0, 0
	for {
		kind, data, e := ws.Read(ctx)
		if e != nil || kind != websocket.MessageBinary || len(data) < 2 {
			return
		}
		if time.Since(epoch) > time.Second {
			epoch = time.Now()
			total = 0
			count = 0
		}
		count++
		total += len(data)
		if count > packetLimit || total > byteLimit {
			return
		}
		dest := int(data[0])
		if dest >= len(m.seats) || dest == auth.Slot || (auth.Slot != 0 && dest != 0) {
			return
		}
		data[0] = byte(auth.Slot)
		l.Lock()
		other := m.peers[dest]
		l.Unlock()
		if other != nil {
			// Drop lagging datagrams rather than stalling the whole room. Unreal
			// handles replication, loss and acknowledgements over its own sockets.
			select {
			case other.send <- data:
			default:
			}
		}
	}
}

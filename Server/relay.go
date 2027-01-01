package main

import (
	"context"
	"encoding/json"
	"log"
	"net/http"
	"sync/atomic"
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
	started := time.Now()
	ws, e := websocket.Accept(w, r, &websocket.AcceptOptions{CompressionMode: websocket.CompressionDisabled})
	if e != nil {
		log.Print("relay rejected phase=upgrade")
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
		log.Printf("relay rejected phase=greeting elapsed_ms=%d", time.Since(started).Milliseconds())
		return
	}
	l.Lock()
	m := l.matches[auth.Match]
	if m == nil || m.closed != 0 || auth.Slot < 0 || auth.Slot >= len(m.seats) ||
		!equal(auth.Ticket, m.seats[auth.Slot].ticket) || m.seats[auth.Slot].left || m.peers[auth.Slot] != nil {
		l.Unlock()
		log.Print("relay rejected phase=reservation")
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
	resumed := m.seats[auth.Slot].lostAt != 0
	m.peers[auth.Slot] = self
	m.seats[auth.Slot].lostAt = 0
	peers := len(m.peers)
	l.Unlock()
	// Keep diagnostics in the service journal. Never pass raw errors, request
	// data, credentials, network addresses or player identifiers to the log.
	var outbound atomic.Uint64
	var failedWrite atomic.Int32
	var inbound, awaiting, dropped uint64
	var status int
	lastInbound := started
	reason := "ready"
	defer func() {
		if code := failedWrite.Load(); code == 1 {
			reason = "ping"
		} else if code == 2 {
			reason = "write"
		}
		log.Printf("relay trace=%d seat=%d close=%s elapsed_ms=%d received=%d sent=%d no_peer=%d saturated=%d status=%d last_rx_ms_ago=%d",
			m.trace, auth.Slot, reason, time.Since(started).Milliseconds(), inbound, outbound.Load(), awaiting, dropped, status, time.Since(lastInbound).Milliseconds())
	}()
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
	log.Printf("relay trace=%d seat=%d ready_ms=%d connected=%d resumed=%t", m.trace, auth.Slot, time.Since(started).Milliseconds(), peers, resumed)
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
					if ctx.Err() == nil {
						failedWrite.Store(1)
					}
					return
				}
			case data := <-self.send:
				timeout, stop := context.WithTimeout(ctx, 4*time.Second)
				e := ws.Write(timeout, websocket.MessageBinary, data)
				stop()
				if e != nil {
					if ctx.Err() == nil {
						failedWrite.Store(2)
					}
					return
				}
				if outbound.Add(1) == 1 {
					log.Printf("relay trace=%d seat=%d first_tx_ms=%d", m.trace, auth.Slot, time.Since(started).Milliseconds())
				}
			}
		}
	}()
	epoch := time.Now()
	total, count := 0, 0
	for {
		kind, data, e := ws.Read(ctx)
		if e != nil {
			reason = "read"
			status = int(websocket.CloseStatus(e))
			if ctx.Err() != nil {
				reason = "cancelled"
			} else if websocket.CloseStatus(e) == websocket.StatusNormalClosure {
				reason = "normal"
			}
			return
		}
		if kind != websocket.MessageBinary || len(data) < 2 {
			reason = "frame"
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
			reason = "rate"
			return
		}
		dest := int(data[0])
		if dest >= len(m.seats) || dest == auth.Slot || (auth.Slot != 0 && dest != 0) {
			reason = "destination"
			return
		}
		lastInbound = time.Now()
		inbound++
		if inbound == 1 {
			log.Printf("relay trace=%d seat=%d first_rx_ms=%d", m.trace, auth.Slot, time.Since(started).Milliseconds())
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
				dropped++
			}
		} else {
			awaiting++
		}
	}
}

package main

import (
	"crypto/ed25519"
	"encoding/json"
	"fmt"
	"promptknight/internal/pkpatch"
)

// Confirm every adjacent release against the publisher's pinned key before
// signing an optional direct download. Do not trust the archive name or an
// unsigned sidecar to identify a published installation.
func history(path string, patch pkpatch.Manifest, key ed25519.PublicKey) error {
	raw, err := pkpatch.ReadRegular(path, pkpatch.MaxSteps*pkpatch.MaxIndex+128)
	if err != nil {
		return err
	}
	var receipts []json.RawMessage
	if json.Unmarshal(raw, &receipts) != nil || len(receipts) < 2 || len(receipts) > pkpatch.MaxSteps {
		return fmt.Errorf("expected two to %d signed steps", pkpatch.MaxSteps)
	}
	version := patch.From
	var steps []pkpatch.Manifest
	for _, receipt := range receipts {
		m, err := pkpatch.VerifyWith(receipt, patch.Platform, version, key)
		if err != nil {
			return err
		}
		steps = append(steps, m)
		version = m.To
	}
	if !patch.Shortens(steps) {
		return fmt.Errorf("patch does not shorten the authenticated route")
	}
	return nil
}

package pkpatch

// MaxSteps bounds both the release history examined on a request and the
// number of additional archives the publisher needs to keep at hand.
const MaxSteps = 4

// Shortens compares a candidate with the authenticated adjacent releases.
// Both endpoints must be byte-identical installations, including executable
// bits. An intermediate notarized Mac release must stay notarized.
func (m Manifest) Shortens(steps []Manifest) bool {
	if !m.Valid() || len(steps) < 2 || len(steps) > MaxSteps {
		return false
	}
	version, tree := m.From, m.Base
	var sum int64
	notarized := false
	for _, part := range steps {
		if !part.Valid() || part.Platform != m.Platform || part.From != version || part.Base != tree || (notarized && !part.Notarized) {
			return false
		}
		version, tree, notarized = part.To, part.Target, part.Notarized
		sum += part.Bytes
	}
	return version == m.To && tree == m.Target && notarized == m.Notarized &&
		steps[len(steps)-1].Installed == m.Installed && m.Bytes < sum
}

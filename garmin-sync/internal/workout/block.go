package workout

// block is a single step, or a repeat group when repeat is above zero.
type block struct {
	repeat       int
	steps        []timedStep
	skipLastRest *bool
}

// timedStep keeps the duration as a float until the limits are checked: a value from Garmin may
// not fit in an int, and a rest that gets skipped may be of any length.
type timedStep struct {
	hrLow     int
	hrHigh    int
	durationS float64
	isRest    bool
	kind      string
}

func totalDurationS(blocks []block) float64 {
	total := 0.0
	for _, b := range blocks {
		for _, step := range b.steps {
			total += float64(b.repetitions()) * step.durationS
		}
	}
	return total
}

// repetitions counts a single step as one.
func (b block) repetitions() int {
	return max(b.repeat, 1)
}

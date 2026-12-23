package workout

import (
	"math"

	"github.com/susseau/treadlink/garmin-sync/internal/garmin"
)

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
}

// Convert keeps the order of the Garmin steps and refuses the whole workout when one of them
// cannot be converted or the result breaks a limit of the device.
func Convert(source garmin.Workout) ([]Item, error) {
	if len(source.Steps) == 0 {
		return nil, RefusalError{Reason: ReasonNoDetails}
	}
	blocks, err := readBlocks(source.Steps)
	if err != nil {
		return nil, err
	}
	blocks = withoutSkippedRests(blocks, source.EstimatedDurationS)
	if err := checkLimits(blocks); err != nil {
		return nil, err
	}
	return itemsOf(blocks), nil
}

func readBlocks(sources []garmin.Step) ([]block, error) {
	blocks := make([]block, 0, len(sources))
	for _, source := range sources {
		read := readSingle
		if source.Kind == "RepeatGroupDTO" {
			read = readGroup
		}
		converted, err := read(source)
		if err != nil {
			return nil, err
		}
		blocks = append(blocks, converted)
	}
	return blocks, nil
}

func readSingle(source garmin.Step) (block, error) {
	step, err := readStep(source)
	if err != nil {
		return block{}, err
	}
	return block{steps: []timedStep{step}}, nil
}

func readGroup(source garmin.Step) (block, error) {
	if len(source.Steps) == 0 {
		return block{}, RefusalError{Reason: ReasonBadStructure}
	}
	repeat, err := readRepeat(source.Iterations)
	if err != nil {
		return block{}, err
	}
	steps := make([]timedStep, 0, len(source.Steps))
	for _, nested := range source.Steps {
		step, err := readStep(nested)
		if err != nil {
			return block{}, err
		}
		steps = append(steps, step)
	}
	return block{repeat: repeat, steps: steps, skipLastRest: source.SkipLastRest}, nil
}

func readRepeat(iterations *float64) (int, error) {
	if iterations == nil || *iterations < 1 || *iterations != math.Trunc(*iterations) {
		return 0, RefusalError{Reason: ReasonBadStructure}
	}
	if *iterations > maxSteps {
		return 0, RefusalError{Reason: ReasonTooManySteps}
	}
	return int(*iterations), nil
}

// readStep refuses a group too, because the device takes no group inside a group.
func readStep(source garmin.Step) (timedStep, error) {
	if source.Kind != "ExecutableStepDTO" {
		return timedStep{}, RefusalError{Reason: ReasonBadStructure}
	}
	if source.EndCondition != "time" || source.EndValue == nil {
		return timedStep{}, RefusalError{Reason: ReasonNotTimed}
	}
	if source.TargetType != "heart.rate.zone" || source.TargetLow == nil || source.TargetHigh == nil {
		return timedStep{}, RefusalError{Reason: ReasonNoHRRange}
	}
	low, high := math.Round(*source.TargetLow), math.Round(*source.TargetHigh)
	if low >= high {
		return timedStep{}, RefusalError{Reason: ReasonNoHRRange}
	}
	return timedStep{
		hrLow:     int(low),
		hrHigh:    int(high),
		durationS: math.Round(*source.EndValue),
		isRest:    source.StepType == "recovery" || source.StepType == "rest",
	}, nil
}

// withoutSkippedRests drops the last rest of a group when Garmin says so. Without the flag, the
// rest stays only when the time Garmin gives for the workout includes it.
func withoutSkippedRests(blocks []block, estimatedDurationS *float64) []block {
	skipByDefault := estimatedDurationS == nil || math.Round(*estimatedDurationS) != totalDurationS(blocks)
	kept := make([]block, 0, len(blocks))
	for _, b := range blocks {
		skip := skipByDefault
		if b.skipLastRest != nil {
			skip = *b.skipLastRest
		}
		if skip && b.endsWithRest() {
			kept = append(kept, b.withoutLastRest()...)
		} else {
			kept = append(kept, b)
		}
	}
	return kept
}

// endsWithRest is false for a group of only a rest: nothing would be left after skipping it.
func (b block) endsWithRest() bool {
	return b.repeat > 0 && len(b.steps) > 1 && b.steps[len(b.steps)-1].isRest
}

// withoutLastRest returns the full repetitions, if any are left, and the steps of the last one.
func (b block) withoutLastRest() []block {
	blocks := make([]block, 0, len(b.steps))
	if b.repeat > 1 {
		blocks = append(blocks, block{repeat: b.repeat - 1, steps: b.steps})
	}
	for _, step := range b.steps[:len(b.steps)-1] {
		blocks = append(blocks, block{steps: []timedStep{step}})
	}
	return blocks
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

func itemsOf(blocks []block) []Item {
	items := make([]Item, 0, len(blocks))
	for _, b := range blocks {
		steps := make([]Step, 0, len(b.steps))
		for _, step := range b.steps {
			steps = append(steps, Step{HRLow: step.hrLow, HRHigh: step.hrHigh, DurationS: int(step.durationS)})
		}
		if b.repeat > 0 {
			items = append(items, Item{Repeat: b.repeat, Steps: steps})
		} else {
			items = append(items, Item{Step: steps[0]})
		}
	}
	return items
}

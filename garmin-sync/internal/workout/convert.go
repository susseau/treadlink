package workout

import (
	"math"

	"github.com/susseau/treadlink/garmin-sync/internal/garmin"
)

const reasonBadStructure = "bad_structure"

// Convert keeps the order of the Garmin steps and refuses the whole workout when one of them
// cannot be converted.
func Convert(source garmin.Workout) ([]Item, error) {
	items := make([]Item, 0, len(source.Steps))
	for _, step := range source.Steps {
		if !isTimedHeartRateStep(step) {
			return nil, RefusalError{Reason: reasonBadStructure}
		}
		items = append(items, Item{Step: Step{
			HRLow:     rounded(*step.TargetLow),
			HRHigh:    rounded(*step.TargetHigh),
			DurationS: rounded(*step.EndValue),
		}})
	}
	return items, nil
}

func isTimedHeartRateStep(step garmin.Step) bool {
	return step.Kind == "ExecutableStepDTO" &&
		step.EndCondition == "time" && step.EndValue != nil &&
		step.TargetType == "heart.rate.zone" && step.TargetLow != nil && step.TargetHigh != nil
}

func rounded(value float64) int {
	return int(math.Round(value))
}

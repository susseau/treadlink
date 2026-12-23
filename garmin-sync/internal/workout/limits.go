package workout

// The limits of the device. Their source is components/workout/workout_plan.c, with the step
// count in its header workout_plan.h; the values here must be the same.
const (
	minStepDurationS = 30
	minDurationS     = 60
	maxDurationS     = 7200
	maxSteps         = 64
)

func checkLimits(blocks []block) error {
	if stepCount(blocks) > maxSteps {
		return RefusalError{Reason: ReasonTooManySteps}
	}
	for _, b := range blocks {
		for _, step := range b.steps {
			if err := checkDuration(step.durationS, minStepDurationS); err != nil {
				return err
			}
		}
	}
	return checkDuration(totalDurationS(blocks), minDurationS)
}

func stepCount(blocks []block) int {
	count := 0
	for _, b := range blocks {
		count += b.repetitions() * len(b.steps)
	}
	return count
}

// checkDuration takes only the minimum: the device has one maximum for a step and the workout.
func checkDuration(durationS, minimumS float64) error {
	if durationS < minimumS {
		return RefusalError{Reason: ReasonTooShort}
	}
	if durationS > maxDurationS {
		return RefusalError{Reason: ReasonTooLong}
	}
	return nil
}

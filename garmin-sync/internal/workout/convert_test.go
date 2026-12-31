// Tests the conversion of a Garmin workout into device steps: the order of steps, repeat groups,
// the kind of a step, the last rest of a group, the device limits and the reason of every refusal.
// Nothing to clean up: the server with the examples is closed by t.Cleanup.
// Run: go -C garmin-sync test ./internal/workout
package workout_test

import (
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"net/http"
	"net/http/httptest"
	"os"
	"slices"
	"strings"
	"testing"

	"github.com/susseau/treadlink/garmin-sync/internal/garmin"
	"github.com/susseau/treadlink/garmin-sync/internal/workout"
)

const (
	accessToken = "access-1"
	workoutUUID = "00000000-0000-4000-8000-000000000026"

	tempoJSON = `[{"hr_low":115,"hr_high":138,"duration_s":600,"kind":"warmup"},{"repeat":2,"steps":[{"hr_low":138,"hr_high":148,"duration_s":480,"kind":"interval"},{"hr_low":107,"hr_high":122,"duration_s":180,"kind":"recovery"}]},{"hr_low":138,"hr_high":148,"duration_s":480,"kind":"interval"},{"hr_low":115,"hr_high":138,"duration_s":600,"kind":"cooldown"}]`
)

var (
	allRestsJSON = `[` + stepJSON("warmup", 600) +
		`,{"repeat":3,"steps":[` + stepJSON("interval", 480) + `,` + stepJSON("recovery", 180) + `]},` +
		stepJSON("cooldown", 600) + `]`
	lastRestSkippedJSON = `[` + stepJSON("warmup", 600) +
		`,{"repeat":2,"steps":[` + stepJSON("interval", 480) + `,` + stepJSON("recovery", 180) + `]},` +
		stepJSON("interval", 480) + `,` + stepJSON("cooldown", 600) + `]`
)

// conversion is a workout the device can run and the JSON of its steps.
type conversion struct {
	source garmin.Workout
	want   string
}

func TestConvert(t *testing.T) {
	t.Run("tempo from the spec", tempoFromTheSpec)
	t.Run("base from the spec", baseFromTheSpec)
	t.Run("unknown step type", unknownStepType)
	t.Run("last rest stays", lastRestStays)
	t.Run("last rest is skipped", lastRestIsSkipped)
	t.Run("last rest of type rest", lastRestOfTypeRest)
	t.Run("group without a rest at the end", groupWithoutRestAtTheEnd)
	t.Run("rest in the middle", restInTheMiddle)
	t.Run("single repetition", singleRepetition)
	t.Run("rounding", rounding)
	t.Run("zero lower bound", zeroLowerBound)
	t.Run("refusals", refusals)
	t.Run("limits that pass", limitsThatPass)
	t.Run("skipped rest is outside the limits", skippedRestIsOutsideTheLimits)
}

func tempoFromTheSpec(t *testing.T) {
	source := example(t, "tempo.json")

	assertConverted(t, conversion{source, tempoJSON})
	assertDuration(t, source, 3000)
}

func baseFromTheSpec(t *testing.T) {
	assertConverted(t, conversion{
		example(t, "base.json"),
		`[{"hr_low":115,"hr_high":138,"duration_s":2580,"kind":"interval"}]`,
	})
}

func unknownStepType(t *testing.T) {
	assertConverted(t, conversion{
		workoutOf(timedStep("other", 480)),
		`[{"hr_low":115,"hr_high":138,"duration_s":480}]`,
	})
}

func lastRestStays(t *testing.T) {
	runConversions(t, map[string]conversion{
		"no flag and the time of all steps": {
			workoutLasting(3180, warmup(600), repeat(3, interval(480), recovery(180)), cooldown(600)),
			allRestsJSON,
		},
		"flag false and a shorter time": {
			workoutLasting(3000, warmup(600),
				withSkipLastRest(false, repeat(3, interval(480), recovery(180))), cooldown(600)),
			allRestsJSON,
		},
	})
}

func lastRestIsSkipped(t *testing.T) {
	runConversions(t, map[string]conversion{
		"flag true and the time of all steps": {
			workoutLasting(3180, warmup(600),
				withSkipLastRest(true, repeat(3, interval(480), recovery(180))), cooldown(600)),
			lastRestSkippedJSON,
		},
		"no flag and no time": {
			workoutOf(warmup(600), repeat(3, interval(480), recovery(180)), cooldown(600)),
			lastRestSkippedJSON,
		},
	})
}

func lastRestOfTypeRest(t *testing.T) {
	assertConverted(t, conversion{
		workoutLasting(1140, repeat(2, interval(480), rest(180))),
		`[{"repeat":1,"steps":[` + stepJSON("interval", 480) + `,` + stepJSON("rest", 180) + `]},` +
			stepJSON("interval", 480) + `]`,
	})
}

func groupWithoutRestAtTheEnd(t *testing.T) {
	runConversions(t, map[string]conversion{
		"last step is an interval": {
			workoutOf(repeat(2, interval(480), interval(180))),
			`[{"repeat":2,"steps":[` + stepJSON("interval", 480) + `,` + stepJSON("interval", 180) + `]}]`,
		},
		"only a recovery": {
			workoutOf(repeat(2, recovery(180))),
			`[{"repeat":2,"steps":[` + stepJSON("recovery", 180) + `]}]`,
		},
	})
}

func restInTheMiddle(t *testing.T) {
	assertConverted(t, conversion{
		workoutLasting(1500, repeat(2, interval(480), recovery(60), interval(120), recovery(180))),
		`[{"repeat":1,"steps":[` + stepJSON("interval", 480) + `,` + stepJSON("recovery", 60) + `,` +
			stepJSON("interval", 120) + `,` + stepJSON("recovery", 180) + `]},` +
			stepJSON("interval", 480) + `,` + stepJSON("recovery", 60) + `,` + stepJSON("interval", 120) + `]`,
	})
}

func singleRepetition(t *testing.T) {
	runConversions(t, map[string]conversion{
		"skipped rest leaves no group": {
			workoutLasting(480, repeat(1, interval(480), recovery(180))),
			`[` + stepJSON("interval", 480) + `]`,
		},
		"flag false keeps the group": {
			workoutLasting(480, withSkipLastRest(false, repeat(1, interval(480), recovery(180)))),
			`[{"repeat":1,"steps":[` + stepJSON("interval", 480) + `,` + stepJSON("recovery", 180) + `]}]`,
		},
	})
}

func rounding(t *testing.T) {
	assertConverted(t, conversion{
		workoutOf(withRange(114.5, 138.4, interval(479.6))),
		`[` + stepJSON("interval", 480) + `]`,
	})
}

func zeroLowerBound(t *testing.T) {
	assertConverted(t, conversion{
		workoutOf(withRange(0, 100, interval(480))),
		`[{"hr_low":0,"hr_high":100,"duration_s":480,"kind":"interval"}]`,
	})
}

func refusals(t *testing.T) {
	t.Run("bad step", badStepRefusals)
	t.Run("limit", limitRefusals)
	t.Run("structure", structureRefusals)
}

func badStepRefusals(t *testing.T) {
	distance := interval(1000)
	distance.EndCondition = "distance"

	timeWithoutValue := interval(480)
	timeWithoutValue.EndValue = nil

	noTarget := interval(480)
	noTarget.TargetType = "no.target"

	noUpperBound := interval(480)
	noUpperBound.TargetHigh = nil

	distanceWithoutHeartRate := distance
	distanceWithoutHeartRate.TargetType = "no.target"

	cases := map[string]struct {
		step   garmin.Step
		reason string
	}{
		"distance":                    {distance, "not_timed"},
		"time without a value":        {timeWithoutValue, "not_timed"},
		"no target":                   {noTarget, "no_hr_range"},
		"no upper bound":              {noUpperBound, "no_hr_range"},
		"empty range":                 {withRange(138, 138, interval(480)), "no_hr_range"},
		"distance without heart rate": {distanceWithoutHeartRate, "not_timed"},
	}
	for name, c := range cases {
		t.Run(name, func(t *testing.T) {
			assertRefused(t, workoutOf(c.step), c.reason)
		})
		t.Run(name+" in a group", func(t *testing.T) {
			assertRefused(t, workoutOf(repeat(2, c.step)), c.reason)
		})
	}
}

func limitRefusals(t *testing.T) {
	cases := map[string]struct {
		source garmin.Workout
		reason string
	}{
		// The second step keeps the sum above its own limit
		"29 s step":       {workoutOf(interval(29), interval(60)), "too_short"},
		"59 s in total":   {workoutOf(interval(59)), "too_short"},
		"7201 s step":     {workoutOf(interval(7201)), "too_long"},
		"7230 s in total": {workoutOf(repeat(2, interval(3600)), interval(30)), "too_long"},
		"65 steps":        {workoutOf(slices.Repeat([]garmin.Step{interval(60)}, 65)...), "too_many_steps"},
		"65 repetitions":  {workoutOf(repeat(65, interval(60))), "too_many_steps"},
	}
	for name, c := range cases {
		t.Run(name, func(t *testing.T) {
			assertRefused(t, c.source, c.reason)
		})
	}
}

func structureRefusals(t *testing.T) {
	noIterations := repeat(2, interval(480))
	noIterations.Iterations = nil

	unknownKind := interval(480)
	unknownKind.Kind = "OtherDTO"

	cases := map[string]struct {
		source garmin.Workout
		reason string
	}{
		"group in a group":    {workoutOf(repeat(2, repeat(2, interval(480)))), "bad_structure"},
		"group without steps": {workoutOf(repeat(2)), "bad_structure"},
		"no iterations":       {workoutOf(noIterations), "bad_structure"},
		"zero iterations":     {workoutOf(repeat(0, interval(480))), "bad_structure"},
		"1.5 iterations":      {workoutOf(repeat(1.5, interval(480))), "bad_structure"},
		"unknown kind":        {workoutOf(unknownKind), "bad_structure"},
		"no steps":            {workoutOf(), "no_details"},
	}
	for name, c := range cases {
		t.Run(name, func(t *testing.T) {
			assertRefused(t, c.source, c.reason)
		})
	}
}

func limitsThatPass(t *testing.T) {
	cases := map[string]garmin.Workout{
		"60 s in total":   workoutOf(interval(60)),
		"7200 s step":     workoutOf(interval(7200)),
		"7200 s in total": workoutOf(repeat(2, interval(3570)), interval(60)),
		"30 s step":       workoutOf(repeat(2, interval(30))),
		"64 steps":        workoutOf(slices.Repeat([]garmin.Step{interval(60)}, 64)...),
	}
	for name, source := range cases {
		t.Run(name, func(t *testing.T) {
			if _, err := workout.Convert(source); err != nil {
				t.Errorf("Convert: %v", err)
			}
		})
	}
}

func skippedRestIsOutsideTheLimits(t *testing.T) {
	steps := slices.Repeat([]garmin.Step{interval(60)}, 63)
	steps = append(steps, repeat(1, interval(60), recovery(60)))

	runConversions(t, map[string]conversion{
		"8400 s before the skip and 7200 s after": {
			workoutOf(repeat(2, interval(3000), recovery(1200))),
			`[{"repeat":1,"steps":[` + stepJSON("interval", 3000) + `,` + stepJSON("recovery", 1200) + `]},` +
				stepJSON("interval", 3000) + `]`,
		},
		"65 steps before the skip and 64 after": {
			workoutOf(steps...),
			`[` + strings.Repeat(stepJSON("interval", 60)+`,`, 63) + stepJSON("interval", 60) + `]`,
		},
	})
}

func runConversions(t *testing.T, cases map[string]conversion) {
	t.Helper()
	for name, c := range cases {
		t.Run(name, func(t *testing.T) {
			assertConverted(t, c)
		})
	}
}

func assertConverted(t *testing.T, c conversion) {
	t.Helper()
	items, err := workout.Convert(c.source)
	if err != nil {
		t.Fatalf("Convert: %v", err)
	}
	got, err := json.Marshal(items)
	if err != nil {
		t.Fatalf("Marshal: %v", err)
	}
	if string(got) != c.want {
		t.Errorf("steps = %s, want %s", got, c.want)
	}
}

func assertDuration(t *testing.T, source garmin.Workout, want int) {
	t.Helper()
	items, err := workout.Convert(source)
	if err != nil {
		t.Fatalf("Convert: %v", err)
	}
	got := 0
	for _, item := range items {
		got += item.DurationS
		for _, step := range item.Steps {
			got += item.Repeat * step.DurationS
		}
	}
	if got != want {
		t.Errorf("duration = %d s, want %d s", got, want)
	}
}

func assertRefused(t *testing.T, source garmin.Workout, reason string) {
	t.Helper()
	_, err := workout.Convert(source)
	var refusal workout.RefusalError
	if !errors.As(err, &refusal) {
		t.Fatalf("error = %v, want a refusal with reason %s", err, reason)
	}
	if refusal.Reason != reason {
		t.Errorf("reason = %s, want %s", refusal.Reason, reason)
	}
}

// stepJSON is the expected JSON of a step built by timedStep.
func stepJSON(kind string, seconds int) string {
	return fmt.Sprintf(`{"hr_low":115,"hr_high":138,"duration_s":%d,"kind":%q}`, seconds, kind)
}

func workoutOf(steps ...garmin.Step) garmin.Workout {
	return garmin.Workout{Name: "Test", Steps: steps}
}

func workoutLasting(seconds float64, steps ...garmin.Step) garmin.Workout {
	source := workoutOf(steps...)
	source.EstimatedDurationS = &seconds
	return source
}

func warmup(seconds float64) garmin.Step   { return timedStep("warmup", seconds) }
func interval(seconds float64) garmin.Step { return timedStep("interval", seconds) }
func recovery(seconds float64) garmin.Step { return timedStep("recovery", seconds) }
func rest(seconds float64) garmin.Step     { return timedStep("rest", seconds) }
func cooldown(seconds float64) garmin.Step { return timedStep("cooldown", seconds) }

func timedStep(stepType string, seconds float64) garmin.Step {
	return withRange(115, 138, garmin.Step{
		Kind:         "ExecutableStepDTO",
		StepType:     stepType,
		EndCondition: "time",
		EndValue:     &seconds,
	})
}

func withRange(low, high float64, step garmin.Step) garmin.Step {
	step.TargetType = "heart.rate.zone"
	step.TargetLow = &low
	step.TargetHigh = &high
	return step
}

func repeat(times float64, steps ...garmin.Step) garmin.Step {
	return garmin.Step{
		Kind:         "RepeatGroupDTO",
		StepType:     "repeat",
		EndCondition: "iterations",
		EndValue:     &times,
		Iterations:   &times,
		Steps:        steps,
	}
}

func withSkipLastRest(skip bool, group garmin.Step) garmin.Step {
	group.SkipLastRest = &skip
	return group
}

// example reads a workout of testdata the way the service does, through the Garmin client.
func example(t *testing.T, name string) garmin.Workout {
	t.Helper()
	content, err := os.ReadFile("../../testdata/" + name)
	if err != nil {
		t.Fatalf("read example: %v", err)
	}
	server := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		if r.Method != http.MethodGet || r.URL.RequestURI() != "/workout-service/fbt-adaptive/"+workoutUUID ||
			r.Header.Get("Authorization") != "Bearer "+accessToken {
			http.NotFound(w, r)
			return
		}
		w.Header().Set("Content-Type", "application/json")
		w.Write(content)
	}))
	t.Cleanup(server.Close)
	client := &garmin.Client{HTTP: server.Client(), APIURL: server.URL}
	source, err := client.Workout(context.Background(), accessToken, workoutUUID)
	if err != nil {
		t.Fatalf("Workout: %v", err)
	}
	return source
}

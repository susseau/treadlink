// Tests which plan entry becomes today's workout and what happens to an access token Garmin
// rejects, on a substituted Garmin, token and clock.
// Nothing to clean up.
// Run: go -C garmin-sync test ./internal/today
package today_test

import (
	"context"
	"errors"
	"fmt"
	"slices"
	"testing"
	"time"

	"github.com/susseau/treadlink/garmin-sync/internal/garmin"
	"github.com/susseau/treadlink/garmin-sync/internal/today"
	"github.com/susseau/treadlink/garmin-sync/internal/workout"
)

const (
	accessToken  = "access-1"
	renewedToken = "access-2"
	baseUUID     = "00000000-0000-4000-8000-000000000023"
	tempoUUID    = "00000000-0000-4000-8000-000000000026"
	cyclingUUID  = "00000000-0000-4000-8000-000000000099"
)

var (
	morning = time.Date(2026, 12, 23, 10, 0, 0, 0, time.UTC)

	baseToday    = garmin.PlanEntry{Date: "2026-12-23", WorkoutUUID: baseUUID, Sport: "running"}
	tempoToday   = garmin.PlanEntry{Date: "2026-12-23", WorkoutUUID: tempoUUID, Sport: "running"}
	cyclingToday = garmin.PlanEntry{Date: "2026-12-23", WorkoutUUID: cyclingUUID, Sport: "cycling"}
	restToday    = garmin.PlanEntry{Date: "2026-12-23", IsRestDay: true}
)

func TestToday(t *testing.T) {
	t.Run("Warsaw date", warsawDate)
	t.Run("first run wins", firstRunWins)
	t.Run("rest day", restDay)
	t.Run("no workout", noWorkout)
	t.Run("run next to a rest entry", runNextToARestEntry)
	t.Run("entry without uuid", entryWithoutUUID)
	t.Run("rejected access token", rejectedAccessToken)
	t.Run("rejected twice", rejectedTwice)
}

func warsawDate(t *testing.T) {
	source := &fakeGarmin{entries: []garmin.PlanEntry{
		{Date: "2026-12-25", WorkoutUUID: baseUUID, Sport: "running"},
		{Date: "2026-12-26", WorkoutUUID: tempoUUID, Sport: "running"},
	}}

	got, err := serviceAt(time.Date(2026, 12, 25, 23, 30, 0, 0, time.UTC), source).Today(context.Background())

	if err != nil {
		t.Fatalf("Today: %v", err)
	}
	if got.Date != "2026-12-26" || got.Name != "Tempo" {
		t.Errorf("got %q on %s, want Tempo on 2026-12-26", got.Name, got.Date)
	}
	if want := []string{"2026-12-26"}; !slices.Equal(source.askedDates, want) {
		t.Errorf("plan asked for %q, want %q", source.askedDates, want)
	}
	assertFetched(t, source, tempoUUID)
}

func firstRunWins(t *testing.T) {
	source := &fakeGarmin{entries: []garmin.PlanEntry{cyclingToday, tempoToday, baseToday}}

	got, err := serviceAt(morning, source).Today(context.Background())

	if err != nil {
		t.Fatalf("Today: %v", err)
	}
	if got.Name != "Tempo" {
		t.Errorf("Name = %q, want Tempo", got.Name)
	}
	assertFetched(t, source, tempoUUID)
}

func restDay(t *testing.T) {
	source := &fakeGarmin{entries: []garmin.PlanEntry{restToday}}

	_, err := serviceAt(morning, source).Today(context.Background())

	if !errors.Is(err, today.ErrRestDay) {
		t.Errorf("error = %v, want ErrRestDay", err)
	}
}

func noWorkout(t *testing.T) {
	plans := map[string][]garmin.PlanEntry{
		"no entries": {},
		"only tomorrow": {
			{Date: "2026-12-24", WorkoutUUID: baseUUID, Sport: "running"},
			{Date: "2026-12-24", IsRestDay: true},
		},
		"only cycling":     {cyclingToday},
		"rest and cycling": {restToday, cyclingToday},
	}
	for name, entries := range plans {
		t.Run(name, func(t *testing.T) {
			_, err := serviceAt(morning, &fakeGarmin{entries: entries}).Today(context.Background())

			if !errors.Is(err, today.ErrNoWorkout) {
				t.Errorf("error = %v, want ErrNoWorkout", err)
			}
		})
	}
}

func runNextToARestEntry(t *testing.T) {
	source := &fakeGarmin{entries: []garmin.PlanEntry{restToday, baseToday}}

	got, err := serviceAt(morning, source).Today(context.Background())

	if err != nil {
		t.Fatalf("Today: %v", err)
	}
	if got.Name != "Baza" {
		t.Errorf("Name = %q, want Baza", got.Name)
	}
}

func entryWithoutUUID(t *testing.T) {
	source := &fakeGarmin{entries: []garmin.PlanEntry{{Date: "2026-12-23", Sport: "running"}}}

	_, err := serviceAt(morning, source).Today(context.Background())

	var refusal workout.RefusalError
	if !errors.As(err, &refusal) || refusal.Reason != "no_details" {
		t.Errorf("error = %v, want a refusal with reason no_details", err)
	}
	assertFetched(t, source)
}

func rejectedAccessToken(t *testing.T) {
	sources := map[string]*fakeGarmin{
		"on the plan": {
			entries:          []garmin.PlanEntry{baseToday},
			planUnauthorized: []string{accessToken},
		},
		"on the steps": {
			entries:             []garmin.PlanEntry{baseToday},
			workoutUnauthorized: []string{accessToken},
		},
	}
	for name, source := range sources {
		t.Run(name, func(t *testing.T) {
			tokens := &fakeTokens{}

			got, err := serviceWith(source, tokens).Today(context.Background())

			if err != nil {
				t.Fatalf("Today: %v", err)
			}
			if got.Name != "Baza" {
				t.Errorf("Name = %q, want Baza", got.Name)
			}
			if want := []string{accessToken}; !slices.Equal(tokens.renewed, want) {
				t.Errorf("renewed tokens %q, want %q", tokens.renewed, want)
			}
			if len(tokens.rejected) != 0 {
				t.Errorf("rejected tokens %q, want none", tokens.rejected)
			}
		})
	}
}

func rejectedTwice(t *testing.T) {
	source := &fakeGarmin{
		entries:          []garmin.PlanEntry{baseToday},
		planUnauthorized: []string{accessToken, renewedToken},
	}
	tokens := &fakeTokens{}

	_, err := serviceWith(source, tokens).Today(context.Background())

	if !errors.Is(err, garmin.ErrLoginRequired) {
		t.Errorf("error = %v, want ErrLoginRequired", err)
	}
	if want := []string{renewedToken}; !slices.Equal(tokens.rejected, want) {
		t.Errorf("rejected tokens %q, want %q", tokens.rejected, want)
	}
	if want := []string{"2026-12-23", "2026-12-23"}; !slices.Equal(source.askedDates, want) {
		t.Errorf("plan asked for %q, want two attempts %q", source.askedDates, want)
	}
	assertFetched(t, source)
}

func serviceAt(now time.Time, source *fakeGarmin) *today.Service {
	return &today.Service{
		Garmin: source,
		Tokens: &fakeTokens{},
		Now:    func() time.Time { return now },
	}
}

func serviceWith(source *fakeGarmin, tokens *fakeTokens) *today.Service {
	return &today.Service{
		Garmin: source,
		Tokens: tokens,
		Now:    func() time.Time { return morning },
	}
}

func assertFetched(t *testing.T, source *fakeGarmin, want ...string) {
	t.Helper()
	if !slices.Equal(source.fetchedUUIDs, want) {
		t.Errorf("fetched workouts %q, want %q", source.fetchedUUIDs, want)
	}
}

// fakeTokens hands out access-1, renews only it, to access-2, and notes what the service renews
// and rejects.
type fakeTokens struct {
	renewed  []string
	rejected []string
}

func (*fakeTokens) Access(context.Context) (string, error) {
	return accessToken, nil
}

func (f *fakeTokens) Renew(_ context.Context, access string) (string, error) {
	f.renewed = append(f.renewed, access)
	if access != accessToken {
		return "", fmt.Errorf("unexpected renewal of %q", access)
	}
	return renewedToken, nil
}

func (f *fakeTokens) Reject(access string) {
	f.rejected = append(f.rejected, access)
}

// fakeGarmin knows the steps of Baza and Tempo only, and refuses any workout or token other than
// access-1 and access-2. planUnauthorized and workoutUnauthorized are the tokens it answers 401.
type fakeGarmin struct {
	entries             []garmin.PlanEntry
	planUnauthorized    []string
	workoutUnauthorized []string
	askedDates          []string
	fetchedUUIDs        []string
}

func (f *fakeGarmin) Plan(_ context.Context, token, date string) ([]garmin.PlanEntry, error) {
	if !isKnownToken(token) {
		return nil, fmt.Errorf("unexpected token %q", token)
	}
	f.askedDates = append(f.askedDates, date)
	if slices.Contains(f.planUnauthorized, token) {
		return nil, fmt.Errorf("garmin plan: %w", garmin.ErrUnauthorized)
	}
	return f.entries, nil
}

func (f *fakeGarmin) Workout(_ context.Context, token, uuid string) (garmin.Workout, error) {
	f.fetchedUUIDs = append(f.fetchedUUIDs, uuid)
	name, known := map[string]string{baseUUID: "Baza", tempoUUID: "Tempo"}[uuid]
	if !isKnownToken(token) || !known {
		return garmin.Workout{}, fmt.Errorf("unexpected token %q or workout %q", token, uuid)
	}
	if slices.Contains(f.workoutUnauthorized, token) {
		return garmin.Workout{}, fmt.Errorf("garmin workout: %w", garmin.ErrUnauthorized)
	}
	duration, low, high := 600.0, 115.0, 138.0
	return garmin.Workout{Name: name, Steps: []garmin.Step{{
		Kind:         "ExecutableStepDTO",
		StepType:     "interval",
		EndCondition: "time",
		TargetType:   "heart.rate.zone",
		EndValue:     &duration,
		TargetLow:    &low,
		TargetHigh:   &high,
	}}}, nil
}

func isKnownToken(token string) bool {
	return token == accessToken || token == renewedToken
}

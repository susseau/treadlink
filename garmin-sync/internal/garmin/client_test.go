// Tests the Garmin Connect client against a substituted Garmin server: the weekly plan and the
// steps of one workout. Nothing to clean up: every server is closed by t.Cleanup.
// Run: go -C garmin-sync test ./internal/garmin
package garmin_test

import (
	"context"
	"encoding/json"
	"errors"
	"io"
	"net/http"
	"net/http/httptest"
	"os"
	"strings"
	"testing"

	"github.com/susseau/treadlink/garmin-sync/internal/garmin"
)

const (
	accessToken = "access-1"
	planDate    = "2026-12-23"
	planQuery   = `query{trainingPlanScalar(calendarDate:"2026-12-23", lang:"en-US", firstDayOfWeek:"monday")}`
	workoutUUID = "00000000-0000-4000-8000-000000000026"
	workoutPath = "/workout-service/fbt-adaptive/" + workoutUUID
)

// answer is what the substituted Garmin sends back for the one request it expects.
type answer struct {
	status int
	body   string
}

func TestClient(t *testing.T) {
	t.Run("plan entries of the week", planEntriesOfTheWeek)
	t.Run("workout steps with a group", workoutStepsWithGroup)
	t.Run("steps of all segments", stepsOfAllSegments)
	t.Run("no plan", noPlan)
	t.Run("unknown plan shape", unknownPlanShape)
	t.Run("rejected token", rejectedToken)
	t.Run("errors carry no private data", errorsCarryNoPrivateData)
}

func planEntriesOfTheWeek(t *testing.T) {
	client := garminWithPlan(t, answer{http.StatusOK, testdata(t, "plan.json")})

	entries, err := client.Plan(context.Background(), accessToken, planDate)

	if err != nil {
		t.Fatalf("Plan: %v", err)
	}
	if len(entries) != 7 {
		t.Fatalf("got %d entries, want 7", len(entries))
	}
	first := garmin.PlanEntry{
		Date:        "2026-12-23",
		WorkoutUUID: "00000000-0000-4000-8000-000000000023",
		Sport:       "running",
		IsRestDay:   false,
	}
	if entries[0] != first {
		t.Errorf("first entry = %+v, want %+v", entries[0], first)
	}
	third := entries[2]
	if third.Date != "2026-12-25" || third.Sport != "" || !third.IsRestDay {
		t.Errorf("third entry = %+v, want a rest day on 2026-12-25 without a sport", third)
	}
}

func workoutStepsWithGroup(t *testing.T) {
	client := garminWithWorkout(t, answer{http.StatusOK, testdata(t, "tempo.json")})

	workout, err := client.Workout(context.Background(), accessToken, workoutUUID)

	if err != nil {
		t.Fatalf("Workout: %v", err)
	}
	if workout.Name != "Tempo" {
		t.Errorf("Name = %q, want Tempo", workout.Name)
	}
	assertValue(t, "EstimatedDurationS", workout.EstimatedDurationS, 3000)
	if len(workout.Steps) != 3 {
		t.Fatalf("got %d steps, want 3", len(workout.Steps))
	}
	group := workout.Steps[1]
	assertValue(t, "group Iterations", group.Iterations, 3)
	if group.SkipLastRest != nil {
		t.Errorf("group SkipLastRest = %v, want nil", *group.SkipLastRest)
	}
	if len(group.Steps) != 2 {
		t.Fatalf("group has %d steps, want 2", len(group.Steps))
	}
	recovery := group.Steps[1]
	if recovery.StepType != "recovery" {
		t.Errorf("StepType = %q, want recovery", recovery.StepType)
	}
	assertValue(t, "recovery EndValue", recovery.EndValue, 180)
	assertValue(t, "recovery TargetLow", recovery.TargetLow, 107)
	assertValue(t, "recovery TargetHigh", recovery.TargetHigh, 122)
}

func stepsOfAllSegments(t *testing.T) {
	client := garminWithWorkout(t, answer{http.StatusOK, `{
		"workoutName": "Two segments",
		"workoutSegments": [
			{"segmentOrder": 1, "workoutSteps": [{
				"type": "ExecutableStepDTO",
				"stepType": {"stepTypeKey": "warmup"},
				"endCondition": {"conditionTypeKey": "time"},
				"endConditionValue": 600.0
			}]},
			{"segmentOrder": 2, "workoutSteps": [{
				"type": "ExecutableStepDTO",
				"stepType": {"stepTypeKey": "cooldown"},
				"endCondition": {"conditionTypeKey": "time"},
				"endConditionValue": 300.0
			}]}
		]
	}`})

	workout, err := client.Workout(context.Background(), accessToken, workoutUUID)

	if err != nil {
		t.Fatalf("Workout: %v", err)
	}
	if len(workout.Steps) != 2 {
		t.Fatalf("got %d steps, want 2", len(workout.Steps))
	}
	if workout.Steps[0].StepType != "warmup" || workout.Steps[1].StepType != "cooldown" {
		t.Errorf("step types = %q, %q, want warmup, cooldown",
			workout.Steps[0].StepType, workout.Steps[1].StepType)
	}
	assertValue(t, "warmup EndValue", workout.Steps[0].EndValue, 600)
	assertValue(t, "cooldown EndValue", workout.Steps[1].EndValue, 300)
}

func noPlan(t *testing.T) {
	bodies := map[string]string{
		"null plan":  `{"data":{"trainingPlanScalar":null}}`,
		"empty list": `{"data":{"trainingPlanScalar":{"trainingPlanWorkoutScheduleDTOS":[]}}}`,
	}
	for name, body := range bodies {
		t.Run(name, func(t *testing.T) {
			client := garminWithPlan(t, answer{http.StatusOK, body})

			entries, err := client.Plan(context.Background(), accessToken, planDate)

			if err != nil {
				t.Fatalf("Plan: %v", err)
			}
			if len(entries) != 0 {
				t.Errorf("got %d entries, want 0", len(entries))
			}
		})
	}
}

func unknownPlanShape(t *testing.T) {
	bodies := map[string]string{
		"null data":   `{"data":null}`,
		"errors only": `{"errors":[{}]}`,
		"not JSON":    `abc`,
	}
	for name, body := range bodies {
		t.Run(name, func(t *testing.T) {
			client := garminWithPlan(t, answer{http.StatusOK, body})

			_, err := client.Plan(context.Background(), accessToken, planDate)

			if err == nil {
				t.Error("Plan returned no error")
			}
		})
	}
}

func rejectedToken(t *testing.T) {
	rejection := answer{http.StatusUnauthorized, `{}`}

	_, planErr := garminWithPlan(t, rejection).Plan(context.Background(), accessToken, planDate)
	_, workoutErr := garminWithWorkout(t, rejection).Workout(context.Background(), accessToken, workoutUUID)

	if !errors.Is(planErr, garmin.ErrUnauthorized) {
		t.Errorf("Plan error = %v, want ErrUnauthorized", planErr)
	}
	if !errors.Is(workoutErr, garmin.ErrUnauthorized) {
		t.Errorf("Workout error = %v, want ErrUnauthorized", workoutErr)
	}
}

func errorsCarryNoPrivateData(t *testing.T) {
	failure := answer{http.StatusInternalServerError, "secret-body"}
	clients := map[string]struct{ plan, workout *garmin.Client }{
		"HTTP 500":      {garminWithPlan(t, failure), garminWithWorkout(t, failure)},
		"closed server": {closedGarmin(t), closedGarmin(t)},
	}
	for name, client := range clients {
		t.Run(name, func(t *testing.T) {
			_, planErr := client.plan.Plan(context.Background(), accessToken, planDate)
			_, workoutErr := client.workout.Workout(context.Background(), accessToken, workoutUUID)

			assertNoPrivateData(t, "Plan", planErr)
			assertNoPrivateData(t, "Workout", workoutErr)
		})
	}
}

func assertNoPrivateData(t *testing.T, operation string, err error) {
	t.Helper()
	if err == nil {
		t.Fatalf("%s returned no error", operation)
	}
	for _, private := range []string{"secret-body", accessToken, workoutUUID} {
		if strings.Contains(err.Error(), private) {
			t.Errorf("%s error %q contains %q", operation, err, private)
		}
	}
}

func assertValue(t *testing.T, name string, got *float64, want float64) {
	t.Helper()
	if got == nil {
		t.Errorf("%s = nil, want %v", name, want)
		return
	}
	if *got != want {
		t.Errorf("%s = %v, want %v", name, *got, want)
	}
}

// garminWithPlan answers only the plan query of planDate sent with accessToken.
func garminWithPlan(t *testing.T, plan answer) *garmin.Client {
	return substitutedGarmin(t, func(r *http.Request) (answer, bool) {
		return plan, r.Method == http.MethodPost && r.URL.RequestURI() == "/graphql-gateway/graphql" &&
			graphQLQuery(r) == planQuery
	})
}

// garminWithWorkout answers only the steps request of workoutUUID sent with accessToken.
func garminWithWorkout(t *testing.T, workout answer) *garmin.Client {
	return substitutedGarmin(t, func(r *http.Request) (answer, bool) {
		return workout, r.Method == http.MethodGet && r.URL.RequestURI() == workoutPath
	})
}

// substitutedGarmin answers 404 to every request without accessToken or not matched by expected.
func substitutedGarmin(t *testing.T, expected func(*http.Request) (answer, bool)) *garmin.Client {
	t.Helper()
	server := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		matched, ok := expected(r)
		if !ok || r.Header.Get("Authorization") != "Bearer "+accessToken {
			http.NotFound(w, r)
			return
		}
		w.Header().Set("Content-Type", "application/json")
		w.WriteHeader(matched.status)
		io.WriteString(w, matched.body)
	}))
	t.Cleanup(server.Close)
	return &garmin.Client{HTTP: server.Client(), APIURL: server.URL}
}

func closedGarmin(t *testing.T) *garmin.Client {
	t.Helper()
	server := httptest.NewServer(http.NotFoundHandler())
	server.Close()
	return &garmin.Client{HTTP: server.Client(), APIURL: server.URL}
}

func graphQLQuery(r *http.Request) string {
	var body struct {
		Query string `json:"query"`
	}
	if err := json.NewDecoder(r.Body).Decode(&body); err != nil {
		return ""
	}
	return body.Query
}

func testdata(t *testing.T, name string) string {
	t.Helper()
	content, err := os.ReadFile("../../testdata/" + name)
	if err != nil {
		t.Fatalf("read example: %v", err)
	}
	return string(content)
}

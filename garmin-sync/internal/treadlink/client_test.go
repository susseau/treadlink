// Tests the TreadLink client against a substituted TreadLink server: the state of the last
// workout and the files that describe it.
// Nothing to clean up: every server is closed by t.Cleanup.
// Run: go -C garmin-sync test ./internal/treadlink
package treadlink_test

import (
	"context"
	"errors"
	"io"
	"net/http"
	"net/http/httptest"
	"strings"
	"testing"

	"github.com/susseau/treadlink/garmin-sync/internal/treadlink"
)

const (
	finishedStatus = `{"version":"0.1.40","workout":{"state":"idle","trace_rows":482,"id":"00ab34cd56ef7890"}}`
	traceCSV       = "t_s,state,speed_kmh\n5,running,6.0\n"
	logJSON        = `[{"t":1,"text":"start"}]`
	configJSON     = `{"wifi_ssid":"home"}`
)

func TestClient(t *testing.T) {
	t.Run("finished run", finishedRun)
	t.Run("over states", overStates)
	t.Run("no run since start", noRunSinceStart)
	t.Run("old firmware", oldFirmware)
	t.Run("malformed id", malformedID)
	t.Run("status without workout", statusWithoutWorkout)
	t.Run("files", files)
	t.Run("failed file", failedFile)
	t.Run("cut trace", cutTrace)
	t.Run("too long trace", tooLongTrace)
	t.Run("longest allowed trace", longestAllowedTrace)
}

func finishedRun(t *testing.T) {
	client := treadLinkWithStatus(t, finishedStatus)

	workout, err := client.Workout(context.Background())

	if err != nil {
		t.Fatalf("Workout: %v", err)
	}
	want := treadlink.Workout{ID: "00ab34cd56ef7890", State: "idle", TraceRows: 482}
	if workout != want {
		t.Errorf("workout = %+v, want %+v", workout, want)
	}
	if !workout.IsOver() {
		t.Error("IsOver = false, want true")
	}
}

func overStates(t *testing.T) {
	states := map[string]bool{
		"idle":     true,
		"stopped":  true,
		"armed":    false,
		"running":  false,
		"hr_lost":  false,
		"hr_high":  false,
		"finished": false,
	}
	for state, want := range states {
		t.Run(state, func(t *testing.T) {
			if got := (treadlink.Workout{State: state}).IsOver(); got != want {
				t.Errorf("IsOver = %t, want %t", got, want)
			}
		})
	}
}

func noRunSinceStart(t *testing.T) {
	client := treadLinkWithStatus(t, `{"workout":{"state":"idle","trace_rows":0,"id":null}}`)

	workout, err := client.Workout(context.Background())

	if err != nil {
		t.Fatalf("Workout: %v", err)
	}
	if workout.ID != "" {
		t.Errorf("ID = %q, want it empty", workout.ID)
	}
}

func oldFirmware(t *testing.T) {
	client := treadLinkWithStatus(t, `{"workout":{"state":"idle","trace_rows":482}}`)

	_, err := client.Workout(context.Background())

	if !errors.Is(err, treadlink.ErrNoWorkoutID) {
		t.Fatalf("error = %v, want ErrNoWorkoutID", err)
	}
	const message = "TreadLink gives no workout id, update its firmware"
	if got := treadlink.ErrNoWorkoutID.Error(); got != message {
		t.Errorf("ErrNoWorkoutID = %q, want %q", got, message)
	}
}

func malformedID(t *testing.T) {
	client := treadLinkWithStatus(t, `{"workout":{"state":"idle","trace_rows":482,"id":"../../etc"}}`)

	_, err := client.Workout(context.Background())

	if err == nil {
		t.Fatal("Workout returned no error")
	}
	if errors.Is(err, treadlink.ErrNoWorkoutID) {
		t.Errorf("error = %v, want one other than ErrNoWorkoutID", err)
	}
}

func statusWithoutWorkout(t *testing.T) {
	client := treadLinkWithStatus(t, `{}`)

	_, err := client.Workout(context.Background())

	if err == nil {
		t.Fatal("Workout returned no error")
	}
	if errors.Is(err, treadlink.ErrNoWorkoutID) {
		t.Errorf("error = %v, want one other than ErrNoWorkoutID", err)
	}
}

func files(t *testing.T) {
	client := substitutedTreadLink(t, workingAnswers())

	got, err := client.Files(context.Background())

	if err != nil {
		t.Fatalf("Files: %v", err)
	}
	want := map[string]string{
		"status.json":       finishedStatus,
		"workout-trace.csv": traceCSV,
		"log.json":          logJSON,
		"config.json":       configJSON,
	}
	if len(got) != len(want) {
		t.Errorf("got %d files, want %d", len(got), len(want))
	}
	for name, content := range want {
		if string(got[name]) != content {
			t.Errorf("%s = %q, want %q", name, got[name], content)
		}
	}
}

func failedFile(t *testing.T) {
	answers := workingAnswers()
	answers["/api/log"] = func(w http.ResponseWriter, _ *http.Request) {
		w.WriteHeader(http.StatusInternalServerError)
	}
	client := substitutedTreadLink(t, answers)

	_, err := client.Files(context.Background())

	if err == nil {
		t.Fatal("Files returned no error")
	}
	for _, part := range []string{"/api/log", "500"} {
		if !strings.Contains(err.Error(), part) {
			t.Errorf("error %q does not contain %q", err, part)
		}
	}
}

func cutTrace(t *testing.T) {
	answers := workingAnswers()
	answers["/api/workout/trace"] = func(w http.ResponseWriter, _ *http.Request) {
		io.WriteString(w, traceCSV)
		// Without the flush the client would get no answer at all instead of a part of it
		w.(http.Flusher).Flush()
		panic(http.ErrAbortHandler)
	}
	client := substitutedTreadLink(t, answers)

	_, err := client.Files(context.Background())

	if err == nil {
		t.Error("Files returned no error for a cut trace")
	}
}

func tooLongTrace(t *testing.T) {
	answers := workingAnswers()
	answers["/api/workout/trace"] = body(strings.Repeat("5", 1048577))
	client := substitutedTreadLink(t, answers)

	got, err := client.Files(context.Background())

	if err == nil {
		t.Fatal("Files returned no error")
	}
	if !strings.Contains(err.Error(), "/api/workout/trace") {
		t.Errorf("error %q does not contain /api/workout/trace", err)
	}
	if len(got) != 0 {
		t.Errorf("got %d files, want none", len(got))
	}
}

func longestAllowedTrace(t *testing.T) {
	answers := workingAnswers()
	answers["/api/workout/trace"] = body(strings.Repeat("5", 1048576))
	client := substitutedTreadLink(t, answers)

	got, err := client.Files(context.Background())

	if err != nil {
		t.Fatalf("Files: %v", err)
	}
	if length := len(got["workout-trace.csv"]); length != 1048576 {
		t.Errorf("trace has %d bytes, want 1048576", length)
	}
}

func treadLinkWithStatus(t *testing.T, status string) *treadlink.Client {
	t.Helper()
	return substitutedTreadLink(t, map[string]http.HandlerFunc{"/api/status": body(status)})
}

func workingAnswers() map[string]http.HandlerFunc {
	return map[string]http.HandlerFunc{
		"/api/status":        body(finishedStatus),
		"/api/workout/trace": body(traceCSV),
		"/api/log":           body(logJSON),
		"/api/config":        body(configJSON),
	}
}

func body(content string) http.HandlerFunc {
	return func(w http.ResponseWriter, _ *http.Request) {
		io.WriteString(w, content)
	}
}

// substitutedTreadLink answers a GET of the given paths. Any other request fails the test.
func substitutedTreadLink(t *testing.T, answers map[string]http.HandlerFunc) *treadlink.Client {
	t.Helper()
	server := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		answer, expected := answers[r.URL.RequestURI()]
		if !expected || r.Method != http.MethodGet {
			t.Errorf("unexpected TreadLink request %s %s", r.Method, r.URL.RequestURI())
			http.NotFound(w, r)
			return
		}
		answer(w, r)
	}))
	t.Cleanup(server.Close)
	return &treadlink.Client{HTTP: server.Client(), BaseURL: server.URL}
}

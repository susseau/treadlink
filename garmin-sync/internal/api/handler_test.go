// Tests the answers of the service: the code of every refusal, the time limit, the panel addresses
// allowed to read them and the health of the service. Nothing to clean up.
// Run: go -C garmin-sync test ./internal/api
package api_test

import (
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"net/http"
	"net/http/httptest"
	"reflect"
	"slices"
	"testing"
	"testing/synctest"
	"time"

	"github.com/susseau/treadlink/garmin-sync/internal/api"
	"github.com/susseau/treadlink/garmin-sync/internal/garmin"
	"github.com/susseau/treadlink/garmin-sync/internal/today"
	"github.com/susseau/treadlink/garmin-sync/internal/workout"
)

const (
	workoutPath = "/api/workout/today"
	healthPath  = "/api/health"
	panelOrigin = "https://tread.example.com"
)

func TestHandler(t *testing.T) {
	t.Run("errors", errorAnswers)
	t.Run("silent Garmin", silentGarmin)
	t.Run("cors", cors)
	t.Run("health", health)
	t.Run("other requests", otherRequests)
}

func errorAnswers(t *testing.T) {
	cases := []struct {
		name   string
		err    error
		status int
		body   string
	}{
		{"rest day", today.ErrRestDay, 404, `{"error":"rest_day"}`},
		{"no workout", today.ErrNoWorkout, 404, `{"error":"no_workout"}`},
		{"unsupported workout", workout.RefusalError{Reason: "too_long"}, 422,
			`{"error":"unsupported_workout","reason":"too_long"}`},
		{"login required", garmin.ErrLoginRequired, 503, `{"error":"login_required"}`},
		{"other error", errors.New("garmin plan: HTTP 500"), 502, `{"error":"garmin_error"}`},
	}
	for _, c := range cases {
		t.Run(c.name, func(t *testing.T) {
			response := send(api.Config{Today: failingWith(c.err)}, http.MethodGet, workoutPath)

			assertAnswer(t, response, c.status, c.body)
		})
		t.Run(c.name+" wrapped", func(t *testing.T) {
			wrapped := fmt.Errorf("today: %w", c.err)

			response := send(api.Config{Today: failingWith(wrapped)}, http.MethodGet, workoutPath)

			assertAnswer(t, response, c.status, c.body)
		})
	}
}

func silentGarmin(t *testing.T) {
	synctest.Test(t, func(t *testing.T) {
		waitForTheEnd := func(ctx context.Context) (today.Workout, error) {
			<-ctx.Done()
			return today.Workout{}, ctx.Err()
		}
		start := time.Now()

		response := send(api.Config{Today: waitForTheEnd}, http.MethodGet, workoutPath)

		assertAnswer(t, response, 502, `{"error":"garmin_error"}`)
		if waited := time.Since(start); waited != 15*time.Second {
			t.Errorf("answered after %s, want 15s", waited)
		}
	})
}

func cors(t *testing.T) {
	results := []struct {
		name   string
		today  func(context.Context) (today.Workout, error)
		status int
	}{
		{"200", baseWorkout, 200},
		{"404", failingWith(today.ErrNoWorkout), 404},
	}
	requests := []struct {
		name    string
		origin  string
		allowed []string
	}{
		{"listed origin", panelOrigin, []string{panelOrigin}},
		{"other origin", "https://evil.example.com", nil},
		{"no origin", "", nil},
	}
	for _, result := range results {
		for _, r := range requests {
			t.Run(r.name+" "+result.name, func(t *testing.T) {
				response := sendFrom(r.origin, result.today)

				assertCORS(t, response, result.status, r.allowed)
			})
		}
	}
}

func health(t *testing.T) {
	cases := []struct {
		name          string
		loginRequired bool
		body          string
	}{
		{"ok", false, `{"status":"ok","version":"1.2.3-abc"}`},
		{"login required", true, `{"status":"login_required","version":"1.2.3-abc"}`},
	}
	for _, c := range cases {
		t.Run(c.name, func(t *testing.T) {
			config := api.Config{
				Today:         notCalled(t),
				LoginRequired: func() bool { return c.loginRequired },
				Version:       "1.2.3-abc",
			}

			response := send(config, http.MethodGet, healthPath)

			assertAnswer(t, response, 200, c.body)
		})
	}
}

func otherRequests(t *testing.T) {
	cases := []struct {
		method string
		path   string
		status int
	}{
		{http.MethodPost, workoutPath, 405},
		{http.MethodGet, "/", 404},
	}
	for _, c := range cases {
		t.Run(c.method+" "+c.path, func(t *testing.T) {
			response := send(api.Config{Today: notCalled(t)}, c.method, c.path)

			if response.Code != c.status {
				t.Errorf("status = %d, want %d", response.Code, c.status)
			}
		})
	}
}

func send(config api.Config, method, path string) *httptest.ResponseRecorder {
	response := httptest.NewRecorder()
	api.New(config).ServeHTTP(response, httptest.NewRequest(method, path, nil))
	return response
}

// sendFrom asks for the workout as a page from origin, or without the header when it is empty.
func sendFrom(origin string, todayFunc func(context.Context) (today.Workout, error)) *httptest.ResponseRecorder {
	request := httptest.NewRequest(http.MethodGet, workoutPath, nil)
	if origin != "" {
		request.Header.Set("Origin", origin)
	}
	response := httptest.NewRecorder()
	api.New(api.Config{Today: todayFunc, Origins: []string{panelOrigin}}).ServeHTTP(response, request)
	return response
}

func failingWith(err error) func(context.Context) (today.Workout, error) {
	return func(context.Context) (today.Workout, error) { return today.Workout{}, err }
}

func baseWorkout(context.Context) (today.Workout, error) {
	return today.Workout{Name: "Baza", Date: "2026-12-23", Steps: []workout.Item{
		{Step: workout.Step{HRLow: 115, HRHigh: 138, DurationS: 2580}},
	}}, nil
}

func notCalled(t *testing.T) func(context.Context) (today.Workout, error) {
	return func(context.Context) (today.Workout, error) {
		t.Error("Today was called")
		return today.Workout{}, errors.New("unexpected call")
	}
}

func assertAnswer(t *testing.T, response *httptest.ResponseRecorder, status int, body string) {
	t.Helper()
	if response.Code != status {
		t.Errorf("status = %d, want %d", response.Code, status)
	}
	if got := response.Header().Get("Content-Type"); got != "application/json" {
		t.Errorf("Content-Type = %q, want application/json", got)
	}
	if !reflect.DeepEqual(decodeJSON(t, response.Body.String()), decodeJSON(t, body)) {
		t.Errorf("body = %s, want %s", response.Body, body)
	}
}

func assertCORS(t *testing.T, response *httptest.ResponseRecorder, status int, allowed []string) {
	t.Helper()
	if response.Code != status {
		t.Errorf("status = %d, want %d", response.Code, status)
	}
	if got := response.Header().Values("Access-Control-Allow-Origin"); !slices.Equal(got, allowed) {
		t.Errorf("Access-Control-Allow-Origin = %q, want %q", got, allowed)
	}
	if got := response.Header().Values("Vary"); !slices.Equal(got, []string{"Origin"}) {
		t.Errorf("Vary = %q, want Origin", got)
	}
}

func decodeJSON(t *testing.T, text string) any {
	t.Helper()
	var value any
	if err := json.Unmarshal([]byte(text), &value); err != nil {
		t.Fatalf("not JSON: %q", text)
	}
	return value
}

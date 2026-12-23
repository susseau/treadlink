// Tests the whole service: a panel request goes through the handler, the token file and a
// substituted Garmin server, with a token file that is missing, damaged or incomplete and
// with a Garmin that fails or rejects the token; also the configuration read from the environment.
// Nothing to clean up: the token file lives in t.TempDir and the server is closed by t.Cleanup.
// Run: go -C garmin-sync test ./cmd/server
package main

import (
	"encoding/json"
	"io"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"reflect"
	"strings"
	"testing"
	"time"

	"github.com/susseau/treadlink/garmin-sync/internal/garmin"
)

const (
	panelOrigin = "https://tread.example.com"
	planQuery   = `query{trainingPlanScalar(calendarDate:"2026-12-23", lang:"en-US", firstDayOfWeek:"monday")}`
	basePath    = "/workout-service/fbt-adaptive/00000000-0000-4000-8000-000000000023"
	tokenJSON   = `{
		"access_token": "access-1",
		"refresh_token": "refresh-1",
		"client_id": "client-1",
		"expires_at": "2099-01-01T00:00:00Z",
		"refreshed_at": "2026-12-23T09:00:00Z"
	}`
	baseWorkoutJSON = `{"name":"Baza","date":"2026-12-23","steps":[{"hr_low":115,"hr_high":138,"duration_s":2580}]}`
)

func TestServer(t *testing.T) {
	t.Run("base workout reaches the panel", baseWorkoutReachesThePanel)
	t.Run("missing token file", missingTokenFile)
	t.Run("damaged token file", damagedTokenFile)
	t.Run("incomplete token file", incompleteTokenFile)
	t.Run("Garmin failures", garminFailures)
	t.Run("token rejected by Garmin", tokenRejectedByGarmin)
	t.Run("configuration", configuration)
}

func baseWorkoutReachesThePanel(t *testing.T) {
	settings := config{tokenFile: writeTokenFile(t, tokenJSON), origins: []string{panelOrigin}}
	handler := newHandler(settings, garminWithBaseWorkout(t), morning)
	request := httptest.NewRequest(http.MethodGet, "/api/workout/today", nil)
	request.Header.Set("Origin", panelOrigin)
	response := httptest.NewRecorder()

	handler.ServeHTTP(response, request)

	if response.Code != http.StatusOK {
		t.Fatalf("status = %d, want 200; body %s", response.Code, response.Body)
	}
	if got := response.Header().Get("Content-Type"); got != "application/json" {
		t.Errorf("Content-Type = %q, want application/json", got)
	}
	if got := response.Header().Get("Access-Control-Allow-Origin"); got != panelOrigin {
		t.Errorf("Access-Control-Allow-Origin = %q, want %q", got, panelOrigin)
	}
	if !reflect.DeepEqual(decodeJSON(t, response.Body.String()), decodeJSON(t, baseWorkoutJSON)) {
		t.Errorf("body = %s, want %s", response.Body, baseWorkoutJSON)
	}
}

func missingTokenFile(t *testing.T) {
	assertLoginRequired(t, filepath.Join(t.TempDir(), "token.json"))
}

func damagedTokenFile(t *testing.T) {
	assertLoginRequired(t, writeTokenFile(t, "abc"))
}

func incompleteTokenFile(t *testing.T) {
	contents := map[string]string{
		"no access token":  `{"refresh_token": "refresh-1"}`,
		"no refresh token": `{"access_token": "access-1"}`,
	}
	for name, content := range contents {
		t.Run(name, func(t *testing.T) {
			assertLoginRequired(t, writeTokenFile(t, content))
		})
	}
}

func garminFailures(t *testing.T) {
	tokenFile := writeTokenFile(t, tokenJSON)
	client := garminWithPlanStatuses(t, http.StatusTooManyRequests, http.StatusInternalServerError)
	handler := newHandler(config{tokenFile: tokenFile}, client, morning)

	afterTooManyRequests := get(handler, "/api/workout/today")
	afterServerError := get(handler, "/api/workout/today")

	assertAnswer(t, afterTooManyRequests, http.StatusBadGateway, `{"error":"garmin_error"}`)
	assertAnswer(t, afterServerError, http.StatusBadGateway, `{"error":"garmin_error"}`)
	assertTokenFileUnchanged(t, tokenFile)
}

func tokenRejectedByGarmin(t *testing.T) {
	tokenFile := writeTokenFile(t, tokenJSON)
	client := garminWithPlanStatuses(t, http.StatusUnauthorized)
	handler := newHandler(config{tokenFile: tokenFile}, client, morning)

	response := get(handler, "/api/workout/today")

	assertAnswer(t, response, http.StatusServiceUnavailable, `{"error":"login_required"}`)
	assertTokenFileUnchanged(t, tokenFile)
}

func configuration(t *testing.T) {
	t.Run("empty PANEL_ORIGINS", func(t *testing.T) {
		t.Setenv("PANEL_ORIGINS", "")

		_, err := loadConfig()

		if err == nil || err.Error() != "PANEL_ORIGINS is empty" {
			t.Errorf("error = %v, want PANEL_ORIGINS is empty", err)
		}
	})
	t.Run("origins without spaces and trailing slash", func(t *testing.T) {
		t.Setenv("PANEL_ORIGINS", "https://tread.example.com/, http://tread.local")

		settings, err := loadConfig()

		if err != nil {
			t.Fatalf("loadConfig: %v", err)
		}
		want := []string{"https://tread.example.com", "http://tread.local"}
		if !reflect.DeepEqual(settings.origins, want) {
			t.Errorf("origins = %q, want %q", settings.origins, want)
		}
	})
}

func morning() time.Time {
	return time.Date(2026, 12, 23, 10, 0, 0, 0, time.UTC)
}

func get(handler http.Handler, path string) *httptest.ResponseRecorder {
	response := httptest.NewRecorder()
	handler.ServeHTTP(response, httptest.NewRequest(http.MethodGet, path, nil))
	return response
}

func assertLoginRequired(t *testing.T, tokenFile string) {
	t.Helper()
	handler := newHandler(config{tokenFile: tokenFile}, garminWithoutRequests(t), morning)

	assertAnswer(t, get(handler, "/api/workout/today"), http.StatusServiceUnavailable,
		`{"error":"login_required"}`)
	assertAnswer(t, get(handler, "/api/health"), http.StatusOK,
		`{"status":"login_required","version":"dev"}`)
}

func assertAnswer(t *testing.T, response *httptest.ResponseRecorder, status int, body string) {
	t.Helper()
	if response.Code != status {
		t.Errorf("status = %d, want %d", response.Code, status)
	}
	if got := strings.TrimSpace(response.Body.String()); got != body {
		t.Errorf("body = %s, want %s", got, body)
	}
}

func assertTokenFileUnchanged(t *testing.T, tokenFile string) {
	t.Helper()
	content, err := os.ReadFile(tokenFile)
	if err != nil {
		t.Fatalf("read token file: %v", err)
	}
	if string(content) != tokenJSON {
		t.Errorf("token file = %s, want it unchanged", content)
	}
}

func writeTokenFile(t *testing.T, content string) string {
	t.Helper()
	path := filepath.Join(t.TempDir(), "token.json")
	if err := os.WriteFile(path, []byte(content), 0o600); err != nil {
		t.Fatalf("write token file: %v", err)
	}
	return path
}

// garminWithBaseWorkout answers the plan of 2026-12-23 and the steps of its workout, both only
// with the token of the file, and 404 to every other request.
func garminWithBaseWorkout(t *testing.T) *garmin.Client {
	t.Helper()
	plan := example(t, "plan.json")
	base := example(t, "base.json")
	server := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		body, expected := "", hasFileToken(r)
		switch {
		case isPlanRequest(r):
			body = plan
		case r.Method == http.MethodGet && r.URL.RequestURI() == basePath:
			body = base
		default:
			expected = false
		}
		if !expected {
			http.NotFound(w, r)
			return
		}
		w.Header().Set("Content-Type", "application/json")
		io.WriteString(w, body)
	}))
	t.Cleanup(server.Close)
	return &garmin.Client{HTTP: server.Client(), APIURL: server.URL}
}

// garminWithPlanStatuses answers the plan requests with the given statuses in order. Any other
// request, or one more plan request, fails the test.
func garminWithPlanStatuses(t *testing.T, statuses ...int) *garmin.Client {
	t.Helper()
	remaining := make(chan int, len(statuses))
	for _, status := range statuses {
		remaining <- status
	}
	server := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		if !hasFileToken(r) || !isPlanRequest(r) {
			t.Errorf("unexpected Garmin request %s %s", r.Method, r.URL.Path)
			http.NotFound(w, r)
			return
		}
		select {
		case status := <-remaining:
			w.WriteHeader(status)
		default:
			t.Error("more plan requests than expected")
			http.NotFound(w, r)
		}
	}))
	t.Cleanup(server.Close)
	return &garmin.Client{HTTP: server.Client(), APIURL: server.URL}
}

func garminWithoutRequests(t *testing.T) *garmin.Client {
	t.Helper()
	return garminWithPlanStatuses(t)
}

func hasFileToken(r *http.Request) bool {
	return r.Header.Get("Authorization") == "Bearer access-1"
}

func isPlanRequest(r *http.Request) bool {
	return r.Method == http.MethodPost && r.URL.RequestURI() == "/graphql-gateway/graphql" &&
		graphQLQuery(r) == planQuery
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

func example(t *testing.T, name string) string {
	t.Helper()
	content, err := os.ReadFile("../../testdata/" + name)
	if err != nil {
		t.Fatalf("read example: %v", err)
	}
	return string(content)
}

func decodeJSON(t *testing.T, text string) any {
	t.Helper()
	var value any
	if err := json.Unmarshal([]byte(text), &value); err != nil {
		t.Fatalf("not JSON: %q", text)
	}
	return value
}

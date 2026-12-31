// Tests the whole service: a panel request goes through the handler, the token file and a
// substituted Garmin server, with a token file that is missing, damaged or incomplete and
// with a Garmin that fails or rejects the token, a token file replaced by a new login and a
// refresh Garmin rejects; also a finished run saved from a substituted TreadLink server and the
// configuration read from the environment.
// Nothing to clean up: the files live in t.TempDir and every server is closed by t.Cleanup.
// Run: go -C garmin-sync test ./cmd/server
package main

import (
	"context"
	"encoding/json"
	"io"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"reflect"
	"slices"
	"strings"
	"testing"
	"time"

	"github.com/susseau/treadlink/garmin-sync/internal/garmin"
)

const (
	panelOrigin = "https://tread.example.com"
	planQuery   = `query{trainingPlanScalar(calendarDate:"2026-12-23", lang:"en-US", firstDayOfWeek:"monday")}`
	basePath    = "/workout-service/fbt-adaptive/00000000-0000-4000-8000-000000000023"
	tokenPath   = "/di-oauth2-service/oauth/token"
	tokenJSON   = `{
		"access_token": "access-1",
		"refresh_token": "refresh-1",
		"client_id": "client-1",
		"expires_at": "2099-01-01T00:00:00Z",
		"refreshed_at": "2026-12-23T09:00:00Z"
	}`
	expiredTokenJSON = `{
		"access_token": "access-1",
		"refresh_token": "refresh-1",
		"client_id": "client-1",
		"expires_at": "2000-01-01T00:00:00Z",
		"refreshed_at": "2000-01-01T00:00:00Z"
	}`
	newLoginJSON = `{
		"access_token": "access-9",
		"refresh_token": "refresh-9",
		"client_id": "client-1",
		"expires_at": "2099-01-01T00:00:00Z",
		"refreshed_at": "2026-12-23T09:30:00Z"
	}`
	baseWorkoutJSON = `{"name":"Baza","date":"2026-12-23","steps":[{"hr_low":115,"hr_high":138,"duration_s":2580,"kind":"interval"}]}`
)

func TestServer(t *testing.T) {
	t.Run("base workout reaches the panel", baseWorkoutReachesThePanel)
	t.Run("missing token file", missingTokenFile)
	t.Run("damaged token file", damagedTokenFile)
	t.Run("incomplete token file", incompleteTokenFile)
	t.Run("Garmin failures", garminFailures)
	t.Run("token rejected by Garmin", tokenRejectedByGarmin)
	t.Run("replaced token file", replacedTokenFile)
	t.Run("Garmin rejects the token", garminRejectsTheToken)
	t.Run("finished run reaches the recordings", finishedRunReachesTheRecordings)
	t.Run("recording is off without an address", recordingIsOffWithoutAnAddress)
	t.Run("configuration", configuration)
}

func baseWorkoutReachesThePanel(t *testing.T) {
	settings := config{tokenFile: writeTokenFile(t, tokenJSON), origins: []string{panelOrigin}}
	handler := serviceHandler(settings, garminWithBaseWorkout(t))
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
	handler := serviceHandler(config{tokenFile: tokenFile}, client)

	afterTooManyRequests := get(handler, "/api/workout/today")
	afterServerError := get(handler, "/api/workout/today")

	assertAnswer(t, afterTooManyRequests, http.StatusBadGateway, `{"error":"garmin_error"}`)
	assertAnswer(t, afterServerError, http.StatusBadGateway, `{"error":"garmin_error"}`)
	assertTokenFileUnchanged(t, tokenFile)
}

func tokenRejectedByGarmin(t *testing.T) {
	tokenFile := writeTokenFile(t, tokenJSON)
	client := garminRejectingRefresh(t, http.StatusUnauthorized)
	handler := serviceHandler(config{tokenFile: tokenFile}, client)

	response := get(handler, "/api/workout/today")

	assertAnswer(t, response, http.StatusServiceUnavailable, `{"error":"login_required"}`)
	assertTokenFileUnchanged(t, tokenFile)
}

func replacedTokenFile(t *testing.T) {
	tokenFile := writeTokenFile(t, tokenJSON)
	client, authorizations := garminWithoutPlan(t)
	handler := serviceHandler(config{tokenFile: tokenFile}, client)

	beforeLogin := get(handler, "/api/workout/today")
	if err := os.WriteFile(tokenFile, []byte(newLoginJSON), 0o600); err != nil {
		t.Fatalf("replace token file: %v", err)
	}
	afterLogin := get(handler, "/api/workout/today")

	assertAnswer(t, beforeLogin, http.StatusNotFound, `{"error":"no_workout"}`)
	assertAnswer(t, afterLogin, http.StatusNotFound, `{"error":"no_workout"}`)
	want := []string{"Bearer access-1", "Bearer access-9"}
	if got := authorizations(); !slices.Equal(got, want) {
		t.Errorf("Garmin got %q, want %q", got, want)
	}
}

func garminRejectsTheToken(t *testing.T) {
	tokenFile := writeTokenFile(t, expiredTokenJSON)
	handler := serviceHandler(config{tokenFile: tokenFile}, garminRejectingRefresh(t))

	workout := get(handler, "/api/workout/today")
	health := get(handler, "/api/health")

	assertAnswer(t, workout, http.StatusServiceUnavailable, `{"error":"login_required"}`)
	assertAnswer(t, health, http.StatusOK, `{"status":"login_required","version":"dev"}`)
	assertTokenFile(t, tokenFile, expiredTokenJSON)
}

func finishedRunReachesTheRecordings(t *testing.T) {
	settings := config{treadlinkURL: treadLinkWithFinishedRun(t), recordingsDir: t.TempDir()}

	_, err := newRecorder(settings).Check(context.Background())

	if err != nil {
		t.Fatalf("Check: %v", err)
	}
	recordings, err := os.ReadDir(settings.recordingsDir)
	if err != nil {
		t.Fatalf("read recordings: %v", err)
	}
	if len(recordings) != 1 {
		t.Fatalf("got %d recordings, want 1", len(recordings))
	}
	if name := recordings[0].Name(); !strings.HasSuffix(name, "_00ab34cd56ef7890") {
		t.Errorf("recording = %q, want it to end with the workout id", name)
	}
}

func recordingIsOffWithoutAnAddress(t *testing.T) {
	recorder := newRecorder(config{treadlinkURL: "", recordingsDir: t.TempDir()})

	if recorder != nil {
		t.Errorf("recorder = %v, want nil", recorder)
	}
}

func configuration(t *testing.T) {
	t.Run("empty PANEL_ORIGINS", emptyPanelOrigins)
	t.Run("origins without spaces and trailing slash", originsWithoutSpacesAndTrailingSlash)
	t.Run("recording without variables", recordingWithoutVariables)
	t.Run("TREADLINK_URL without trailing slash", treadLinkURLWithoutTrailingSlash)
	t.Run("TREADLINK_URL without http", treadLinkURLWithoutHTTP)
}

func emptyPanelOrigins(t *testing.T) {
	t.Setenv("PANEL_ORIGINS", "")

	_, err := loadConfig()

	if err == nil || err.Error() != "PANEL_ORIGINS is empty" {
		t.Errorf("error = %v, want PANEL_ORIGINS is empty", err)
	}
}

func originsWithoutSpacesAndTrailingSlash(t *testing.T) {
	t.Setenv("PANEL_ORIGINS", "https://tread.example.com/, http://tread.local")

	settings, err := loadConfig()

	if err != nil {
		t.Fatalf("loadConfig: %v", err)
	}
	want := []string{"https://tread.example.com", "http://tread.local"}
	if !reflect.DeepEqual(settings.origins, want) {
		t.Errorf("origins = %q, want %q", settings.origins, want)
	}
}

func recordingWithoutVariables(t *testing.T) {
	t.Setenv("PANEL_ORIGINS", panelOrigin)
	t.Setenv("TREADLINK_URL", "")

	settings, err := loadConfig()

	if err != nil {
		t.Fatalf("loadConfig: %v", err)
	}
	if settings.treadlinkURL != "" {
		t.Errorf("treadlinkURL = %q, want it empty", settings.treadlinkURL)
	}
	if settings.recordingsDir != "/data/workouts" {
		t.Errorf("recordingsDir = %q, want /data/workouts", settings.recordingsDir)
	}
}

func treadLinkURLWithoutTrailingSlash(t *testing.T) {
	t.Setenv("PANEL_ORIGINS", panelOrigin)
	t.Setenv("TREADLINK_URL", "http://tread.local/")

	settings, err := loadConfig()

	if err != nil {
		t.Fatalf("loadConfig: %v", err)
	}
	if settings.treadlinkURL != "http://tread.local" {
		t.Errorf("treadlinkURL = %q, want http://tread.local", settings.treadlinkURL)
	}
}

func treadLinkURLWithoutHTTP(t *testing.T) {
	t.Setenv("PANEL_ORIGINS", panelOrigin)
	t.Setenv("TREADLINK_URL", "tread.local")

	_, err := loadConfig()

	const want = `TREADLINK_URL is not an http address: "tread.local"`
	if err == nil || err.Error() != want {
		t.Errorf("error = %v, want %s", err, want)
	}
}

func morning() time.Time {
	return time.Date(2026, 12, 23, 10, 0, 0, 0, time.UTC)
}

// serviceHandler wires the handler and its token source the way main does.
func serviceHandler(settings config, client *garmin.Client) http.Handler {
	tokens := newTokens(settings, client)
	return newHandler(settings, newService(tokens, client, morning), tokens)
}

func get(handler http.Handler, path string) *httptest.ResponseRecorder {
	response := httptest.NewRecorder()
	handler.ServeHTTP(response, httptest.NewRequest(http.MethodGet, path, nil))
	return response
}

func assertLoginRequired(t *testing.T, tokenFile string) {
	t.Helper()
	handler := serviceHandler(config{tokenFile: tokenFile}, garminWithoutRequests(t))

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
	assertTokenFile(t, tokenFile, tokenJSON)
}

func assertTokenFile(t *testing.T, tokenFile, want string) {
	t.Helper()
	content, err := os.ReadFile(tokenFile)
	if err != nil {
		t.Fatalf("read token file: %v", err)
	}
	if string(content) != want {
		t.Errorf("token file = %s, want it unchanged: %s", content, want)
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

// treadLinkWithFinishedRun returns the address of a TreadLink that answers a GET of the state and
// the files of one finished run. Any other request fails the test.
func treadLinkWithFinishedRun(t *testing.T) string {
	t.Helper()
	bodies := map[string]string{
		"/api/status":        `{"workout":{"state":"idle","trace_rows":482,"id":"00ab34cd56ef7890"}}`,
		"/api/workout/trace": "t_s,state,speed_kmh\n5,running,6.0\n",
		"/api/log":           `[]`,
		"/api/config":        `{}`,
	}
	server := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		body, expected := bodies[r.URL.RequestURI()]
		if !expected || r.Method != http.MethodGet {
			t.Errorf("unexpected TreadLink request %s %s", r.Method, r.URL.RequestURI())
			http.NotFound(w, r)
			return
		}
		io.WriteString(w, body)
	}))
	t.Cleanup(server.Close)
	return server.URL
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
	server := httptest.NewServer(planStatuses(t, statuses))
	t.Cleanup(server.Close)
	return &garmin.Client{HTTP: server.Client(), APIURL: server.URL}
}

// garminRejectingRefresh answers 400 to the refresh of refresh-1, and the plan requests like
// garminWithPlanStatuses.
func garminRejectingRefresh(t *testing.T, statuses ...int) *garmin.Client {
	t.Helper()
	answerPlan := planStatuses(t, statuses)
	server := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		if isRefreshRequest(r) {
			w.WriteHeader(http.StatusBadRequest)
			return
		}
		answerPlan(w, r)
	}))
	t.Cleanup(server.Close)
	return &garmin.Client{HTTP: server.Client(), APIURL: server.URL, TokenURL: server.URL + tokenPath}
}

// garminWithoutPlan answers every plan request that there is no plan, and returns the
// Authorization headers it got so far. Any other request fails the test.
func garminWithoutPlan(t *testing.T) (*garmin.Client, func() []string) {
	t.Helper()
	received := make(chan string, 8)
	server := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		if !isPlanRequest(r) {
			t.Errorf("unexpected Garmin request %s %s", r.Method, r.URL.Path)
			http.NotFound(w, r)
			return
		}
		select {
		case received <- r.Header.Get("Authorization"):
		default:
			t.Error("more plan requests than expected")
		}
		w.Header().Set("Content-Type", "application/json")
		io.WriteString(w, `{"data":{"trainingPlanScalar":null}}`)
	}))
	t.Cleanup(server.Close)
	authorizations := func() []string {
		got := []string{}
		for range len(received) {
			got = append(got, <-received)
		}
		return got
	}
	return &garmin.Client{HTTP: server.Client(), APIURL: server.URL}, authorizations
}

func planStatuses(t *testing.T, statuses []int) http.HandlerFunc {
	remaining := make(chan int, len(statuses))
	for _, status := range statuses {
		remaining <- status
	}
	return func(w http.ResponseWriter, r *http.Request) {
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
	}
}

func garminWithoutRequests(t *testing.T) *garmin.Client {
	t.Helper()
	return garminWithPlanStatuses(t)
}

func hasFileToken(r *http.Request) bool {
	return r.Header.Get("Authorization") == "Bearer access-1"
}

func isRefreshRequest(r *http.Request) bool {
	return r.Method == http.MethodPost && r.URL.RequestURI() == tokenPath &&
		r.PostFormValue("refresh_token") == "refresh-1"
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

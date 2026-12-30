// Tests one check of the recorder against a substituted TreadLink server: a finished workout is
// saved once, also after a restart, and a workout in progress, a missing one or a failed download
// leaves no directory.
// Nothing to clean up: the files live in t.TempDir and every server is closed by t.Cleanup.
// Run: go -C garmin-sync test ./internal/recording
package recording_test

import (
	"context"
	"io"
	"net/http"
	"net/http/httptest"
	"path/filepath"
	"slices"
	"sync"
	"testing"

	"github.com/susseau/treadlink/garmin-sync/internal/recording"
	"github.com/susseau/treadlink/garmin-sync/internal/treadlink"
)

const (
	finishedStatus = `{"workout":{"state":"idle","trace_rows":482,"id":"00ab34cd56ef7890"}}`
	traceCSV       = "t_s,state,speed_kmh\n5,running,6.0\n"
)

func TestRecorderCheck(t *testing.T) {
	t.Run("finished run is saved once", finishedRunIsSavedOnce)
	t.Run("restart", restart)
	t.Run("next run", nextRun)
	t.Run("run in progress", runInProgress)
	t.Run("no run", noRun)
	t.Run("run started during download", runStartedDuringDownload)
	t.Run("failed download", failedDownload)
	t.Run("failed first state read", failedFirstStateRead)
}

func finishedRunIsSavedOnce(t *testing.T) {
	device := newDevice(t, finishedStatus)
	dir := t.TempDir()
	recorder := newRecorder(device, dir)

	assertCheckSucceeds(t, recorder, false)
	device.takeRequests()
	assertCheckSucceeds(t, recorder, false)

	assertOnlyStatusRequest(t, device)
	assertEntries(t, dir, workoutDirectory)
	assertFile(t, filepath.Join(dir, workoutDirectory, "workout-trace.csv"), traceCSV)
}

func restart(t *testing.T) {
	device := newDevice(t, finishedStatus)
	dir := t.TempDir()

	assertCheckSucceeds(t, newRecorder(device, dir), false)
	assertCheckSucceeds(t, newRecorder(device, dir), false)

	assertEntries(t, dir, workoutDirectory)
}

func nextRun(t *testing.T) {
	device := newDevice(t, finishedStatus)
	dir := t.TempDir()
	recorder := newRecorder(device, dir)

	assertCheckSucceeds(t, recorder, false)
	device.setStatus(`{"workout":{"state":"idle","trace_rows":482,"id":"11ab34cd56ef7890"}}`)
	assertCheckSucceeds(t, recorder, false)

	assertEntries(t, dir, workoutDirectory, "2026-12-30T18-05-12_11ab34cd56ef7890")
}

func runInProgress(t *testing.T) {
	device := newDevice(t, `{"workout":{"state":"running","trace_rows":100,"id":"00ab34cd56ef7890"}}`)
	dir := t.TempDir()

	assertCheckSucceeds(t, newRecorder(device, dir), true)

	assertOnlyStatusRequest(t, device)
	assertEntries(t, dir)
}

func noRun(t *testing.T) {
	statuses := map[string]string{
		"none since start":         `{"workout":{"state":"idle","trace_rows":0,"id":null}}`,
		"start ended before a run": `{"workout":{"state":"idle","trace_rows":0,"id":"00ab34cd56ef7890"}}`,
	}
	for name, status := range statuses {
		t.Run(name, func(t *testing.T) {
			device := newDevice(t, status)
			dir := t.TempDir()

			assertCheckSucceeds(t, newRecorder(device, dir), false)

			assertOnlyStatusRequest(t, device)
			assertEntries(t, dir)
		})
	}
}

func runStartedDuringDownload(t *testing.T) {
	device := newDevice(t, finishedStatus)
	device.setStatusAfterTrace(`{"workout":{"state":"armed","trace_rows":0,"id":"11ab34cd56ef7890"}}`)
	dir := t.TempDir()

	assertCheckFails(t, newRecorder(device, dir), true)

	assertEntries(t, dir)
}

func failedDownload(t *testing.T) {
	device := newDevice(t, finishedStatus)
	device.setTraceCode(http.StatusInternalServerError)
	dir := t.TempDir()
	recorder := newRecorder(device, dir)

	assertCheckFails(t, recorder, true)
	assertEntries(t, dir)

	device.setTraceCode(http.StatusOK)
	assertCheckSucceeds(t, recorder, false)
	assertEntries(t, dir, workoutDirectory)
}

func failedFirstStateRead(t *testing.T) {
	device := newDevice(t, finishedStatus)
	device.setStatusCode(http.StatusInternalServerError)
	dir := t.TempDir()

	assertCheckFails(t, newRecorder(device, dir), false)

	assertOnlyStatusRequest(t, device)
	assertEntries(t, dir)
}

func newRecorder(device *device, dir string) *recording.Recorder {
	return &recording.Recorder{
		TreadLink: device.client,
		Store:     recording.Store{Dir: dir},
		Now:       evening,
	}
}

func assertCheckSucceeds(t *testing.T, recorder *recording.Recorder, wantPending bool) {
	t.Helper()
	pending, err := recorder.Check(context.Background())
	if err != nil {
		t.Fatalf("Check: %v", err)
	}
	if pending != wantPending {
		t.Errorf("pending = %t, want %t", pending, wantPending)
	}
}

func assertCheckFails(t *testing.T, recorder *recording.Recorder, wantPending bool) {
	t.Helper()
	pending, err := recorder.Check(context.Background())
	if err == nil {
		t.Error("Check returned no error")
	}
	if pending != wantPending {
		t.Errorf("pending = %t, want %t", pending, wantPending)
	}
}

func assertOnlyStatusRequest(t *testing.T, device *device) {
	t.Helper()
	if got, want := device.takeRequests(), []string{"/api/status"}; !slices.Equal(got, want) {
		t.Errorf("TreadLink got %q, want %q", got, want)
	}
}

// device is a substituted TreadLink whose answers change between and during checks.
type device struct {
	client *treadlink.Client

	mutex            sync.Mutex
	status           string
	statusCode       int
	statusAfterTrace string
	traceCode        int
	requests         []string
}

// newDevice answers only the four GET paths the recorder needs. Any other request fails the test.
func newDevice(t *testing.T, status string) *device {
	t.Helper()
	d := &device{status: status, statusCode: http.StatusOK, traceCode: http.StatusOK}
	server := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		code, body := d.answer(r)
		if code == http.StatusNotFound {
			t.Errorf("unexpected TreadLink request %s %s", r.Method, r.URL.RequestURI())
		}
		w.WriteHeader(code)
		io.WriteString(w, body)
	}))
	t.Cleanup(server.Close)
	d.client = &treadlink.Client{HTTP: server.Client(), BaseURL: server.URL}
	return d
}

func (d *device) answer(r *http.Request) (code int, body string) {
	d.mutex.Lock()
	defer d.mutex.Unlock()
	d.requests = append(d.requests, r.URL.RequestURI())
	switch r.Method + " " + r.URL.RequestURI() {
	case "GET /api/status":
		return d.statusCode, d.status
	case "GET /api/workout/trace":
		if d.statusAfterTrace != "" {
			d.status = d.statusAfterTrace
		}
		return d.traceCode, traceCSV
	case "GET /api/log":
		return http.StatusOK, `[]`
	case "GET /api/config":
		return http.StatusOK, `{}`
	default:
		return http.StatusNotFound, ""
	}
}

func (d *device) setStatus(status string) {
	d.mutex.Lock()
	defer d.mutex.Unlock()
	d.status = status
}

func (d *device) setStatusCode(code int) {
	d.mutex.Lock()
	defer d.mutex.Unlock()
	d.statusCode = code
}

func (d *device) setStatusAfterTrace(status string) {
	d.mutex.Lock()
	defer d.mutex.Unlock()
	d.statusAfterTrace = status
}

func (d *device) setTraceCode(code int) {
	d.mutex.Lock()
	defer d.mutex.Unlock()
	d.traceCode = code
}

// takeRequests returns the paths requested since the last call.
func (d *device) takeRequests() []string {
	d.mutex.Lock()
	defer d.mutex.Unlock()
	taken := d.requests
	d.requests = nil
	return taken
}

// Tests one check of the recorder against a substituted TreadLink server: a finished workout is
// saved once, also after a restart, and a workout in progress, a missing one or a failed download
// leaves no directory. Tests also the loop of checks: how often it asks, what it logs and when it
// ends. The loop runs on the fake clock of testing/synctest, which does not work with sockets, so
// there TreadLink is an http.RoundTripper.
// Nothing to clean up: the files live in t.TempDir, and t.Cleanup closes every server and restores
// the log output.
// Run: go -C garmin-sync test -race ./internal/recording
package recording_test

import (
	"bytes"
	"context"
	"errors"
	"io"
	"log"
	"net/http"
	"net/http/httptest"
	"path/filepath"
	"slices"
	"strings"
	"sync"
	"testing"
	"testing/synctest"
	"time"

	"github.com/susseau/treadlink/garmin-sync/internal/recording"
	"github.com/susseau/treadlink/garmin-sync/internal/treadlink"
)

const (
	finishedStatus = `{"workout":{"state":"idle","trace_rows":482,"id":"00ab34cd56ef7890"}}`
	noRunStatus    = `{"workout":{"state":"idle","trace_rows":0,"id":null}}`
	traceCSV       = "t_s,state,speed_kmh\n5,running,6.0\n"
)

var errConnection = errors.New("connection refused")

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
		"none since start":         noRunStatus,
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

func TestRecorderRun(t *testing.T) {
	t.Run("quiet when idle", onFakeClock(quietWhenIdle))
	t.Run("slow check does not shift the next one", onFakeClock(slowCheckDoesNotShiftTheNextOne))
	t.Run("every minute during a run", onFakeClock(everyMinuteDuringARun))
	t.Run("retry after a failed download", onFakeClock(retryAfterAFailedDownload))
	t.Run("lost connection during a run", onFakeClock(lostConnectionDuringARun))
	t.Run("repeated error is logged once", onFakeClock(repeatedErrorIsLoggedOnce))
	t.Run("error is logged again after a success", onFakeClock(errorIsLoggedAgainAfterASuccess))
	t.Run("stops with the context", onFakeClock(stopsWithTheContext))
	t.Run("stop during a check is not logged", onFakeClock(stopDuringACheckIsNotLogged))
}

func onFakeClock(test func(*testing.T)) func(*testing.T) {
	return func(t *testing.T) { synctest.Test(t, test) }
}

func quietWhenIdle(t *testing.T) {
	scheduled := newScheduledDevice(t, alwaysIdle)

	scheduled.runRecorder(t.TempDir(), 25*time.Minute)

	assertCheckedAtMinutes(t, scheduled, 0, 10, 20)
}

func slowCheckDoesNotShiftTheNextOne(t *testing.T) {
	scheduled := newScheduledDevice(t, func(time.Duration, *device) error {
		time.Sleep(20 * time.Second)
		return nil
	})

	scheduled.runRecorder(t.TempDir(), 25*time.Minute)

	assertCheckedAtMinutes(t, scheduled, 0, 10, 20)
}

func everyMinuteDuringARun(t *testing.T) {
	scheduled := newScheduledDevice(t, func(elapsed time.Duration, device *device) error {
		switch {
		case elapsed >= 13*time.Minute:
			device.setStatus(`{"workout":{"state":"idle","trace_rows":96,"id":"11ab34cd56ef7890"}}`)
		case elapsed >= 5*time.Minute:
			device.setStatus(`{"workout":{"state":"running","trace_rows":60,"id":"11ab34cd56ef7890"}}`)
		}
		return nil
	})
	dir := t.TempDir()

	scheduled.runRecorder(dir, 25*time.Minute)

	// The check that saves reads the state three times: at its start, as status.json and after
	// the download
	assertCheckedAtMinutes(t, scheduled, 0, 10, 11, 12, 13, 13, 13, 23)
	// 13 minutes after evening
	assertEntries(t, dir, "2026-12-30T18-18-12_11ab34cd56ef7890")
}

func retryAfterAFailedDownload(t *testing.T) {
	scheduled := newScheduledDevice(t, func(elapsed time.Duration, device *device) error {
		device.setStatus(finishedStatus)
		device.setTraceCode(http.StatusOK)
		if elapsed == 0 {
			device.setTraceCode(http.StatusInternalServerError)
		}
		return nil
	})
	dir := t.TempDir()

	scheduled.runRecorder(dir, 25*time.Minute)

	// 1 minute after evening
	assertEntries(t, dir, "2026-12-30T18-06-12_00ab34cd56ef7890")
}

func lostConnectionDuringARun(t *testing.T) {
	scheduled := newScheduledDevice(t, func(elapsed time.Duration, device *device) error {
		if elapsed > 0 {
			return errConnection
		}
		device.setStatus(`{"workout":{"state":"running","trace_rows":100,"id":"00ab34cd56ef7890"}}`)
		return nil
	})

	scheduled.runRecorder(t.TempDir(), 25*time.Minute)

	assertCheckedAtMinutes(t, scheduled, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 20)
}

func repeatedErrorIsLoggedOnce(t *testing.T) {
	logged := captureLog(t)
	scheduled := newScheduledDevice(t, func(elapsed time.Duration, device *device) error {
		if elapsed < 20*time.Minute {
			return errConnection
		}
		device.setStatusCode(http.StatusInternalServerError)
		return nil
	})

	scheduled.runRecorder(t.TempDir(), 25*time.Minute)

	assertLogged(t, logged, "connection refused", "HTTP 500")
}

func errorIsLoggedAgainAfterASuccess(t *testing.T) {
	logged := captureLog(t)
	scheduled := newScheduledDevice(t, func(elapsed time.Duration, _ *device) error {
		if elapsed == 10*time.Minute {
			return nil
		}
		return errConnection
	})

	scheduled.runRecorder(t.TempDir(), 25*time.Minute)

	assertLogged(t, logged, "connection refused", "connection refused")
}

func stopsWithTheContext(t *testing.T) {
	scheduled := newScheduledDevice(t, alwaysIdle)

	scheduled.runRecorder(t.TempDir(), 5*time.Minute)
	returnedAfter := time.Since(scheduled.started)
	time.Sleep(20 * time.Minute)
	synctest.Wait()

	if returnedAfter != 5*time.Minute {
		t.Errorf("Run returned after %v, want 5m", returnedAfter)
	}
	assertCheckedAtMinutes(t, scheduled, 0)
}

func stopDuringACheckIsNotLogged(t *testing.T) {
	logged := captureLog(t)
	scheduled := newScheduledDevice(t, func(time.Duration, *device) error {
		time.Sleep(20 * time.Second)
		return errConnection
	})

	scheduled.runRecorder(t.TempDir(), 10*time.Second)

	assertLogged(t, logged)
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

func assertCheckedAtMinutes(t *testing.T, scheduled *scheduledDevice, want ...int) {
	t.Helper()
	wantAt := []time.Duration{}
	for _, minute := range want {
		wantAt = append(wantAt, time.Duration(minute)*time.Minute)
	}
	if got := scheduled.statusRequestsAt; !slices.Equal(got, wantAt) {
		t.Errorf("state asked at %v, want %v", got, wantAt)
	}
}

// assertLogged wants one log line for each want, in that order, and no other line.
func assertLogged(t *testing.T, logged *bytes.Buffer, want ...string) {
	t.Helper()
	lines := slices.Collect(strings.Lines(logged.String()))
	if !slices.EqualFunc(lines, want, strings.Contains) {
		t.Errorf("log has %q, want lines with %q", lines, want)
	}
}

func captureLog(t *testing.T) *bytes.Buffer {
	t.Helper()
	previous := log.Writer()
	t.Cleanup(func() { log.SetOutput(previous) })
	logged := &bytes.Buffer{}
	log.SetOutput(logged)
	return logged
}

// scheduledDevice is a substituted TreadLink without a socket, whose answers depend on the time
// since its creation.
type scheduledDevice struct {
	t       *testing.T
	device  *device
	started time.Time
	// schedule sets the answers of device before every request; its error is a lost connection
	schedule         func(elapsed time.Duration, device *device) error
	statusRequestsAt []time.Duration
}

func newScheduledDevice(t *testing.T, schedule func(time.Duration, *device) error) *scheduledDevice {
	t.Helper()
	scheduled := &scheduledDevice{
		t:        t,
		device:   &device{status: noRunStatus, statusCode: http.StatusOK, traceCode: http.StatusOK},
		started:  time.Now(),
		schedule: schedule,
	}
	scheduled.device.client = &treadlink.Client{
		HTTP:    &http.Client{Transport: scheduled},
		BaseURL: "http://treadlink.test",
	}
	return scheduled
}

func alwaysIdle(time.Duration, *device) error {
	return nil
}

// runRecorder returns when Run does. The clock of the recorder starts at evening, so the name of a
// saved directory tells when it was saved.
func (s *scheduledDevice) runRecorder(dir string, duration time.Duration) {
	ctx, cancel := context.WithTimeout(context.Background(), duration)
	defer cancel()
	recorder := newRecorder(s.device, dir)
	recorder.Now = func() time.Time { return evening().Add(time.Since(s.started)) }
	recorder.Run(ctx)
}

func (s *scheduledDevice) RoundTrip(r *http.Request) (*http.Response, error) {
	elapsed := time.Since(s.started)
	if r.URL.RequestURI() == "/api/status" {
		s.statusRequestsAt = append(s.statusRequestsAt, elapsed)
	}
	if err := s.schedule(elapsed, s.device); err != nil {
		return nil, err
	}
	code, body := s.device.answer(s.t, r)
	return &http.Response{
		StatusCode: code,
		Header:     http.Header{},
		Body:       io.NopCloser(strings.NewReader(body)),
		Request:    r,
	}, nil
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

func newDevice(t *testing.T, status string) *device {
	t.Helper()
	d := &device{status: status, statusCode: http.StatusOK, traceCode: http.StatusOK}
	server := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		code, body := d.answer(t, r)
		w.WriteHeader(code)
		io.WriteString(w, body)
	}))
	t.Cleanup(server.Close)
	d.client = &treadlink.Client{HTTP: server.Client(), BaseURL: server.URL}
	return d
}

// answer knows only the four GET paths the recorder needs. Any other request fails the test.
func (d *device) answer(t *testing.T, r *http.Request) (code int, body string) {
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
		t.Errorf("unexpected TreadLink request %s %s", r.Method, r.URL.RequestURI())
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

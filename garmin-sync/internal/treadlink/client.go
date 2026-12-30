// Package treadlink reads the state and the files of the last workout from TreadLink.
package treadlink

import (
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"net/http"
	"regexp"
)

// ErrNoWorkoutID means the firmware is older than workout ids, so a saved workout could not be
// told from the next one.
var ErrNoWorkoutID = errors.New("TreadLink gives no workout id, update its firmware")

const (
	statusPath = "/api/status"
	// The cap only stops a runaway response; the longest trace is far below it
	maxResponseBytes = 1 << 20
)

// filePaths are the names of the workout files and where TreadLink serves them.
var filePaths = map[string]string{
	"status.json":       statusPath,
	"workout-trace.csv": "/api/workout/trace",
	"log.json":          "/api/log",
	"config.json":       "/api/config",
}

// The id becomes a part of a directory name, so nothing else may pass.
var workoutID = regexp.MustCompile(`^[0-9a-f]{16}$`)

// Client asks the HTTP API of one TreadLink.
type Client struct {
	HTTP    *http.Client
	BaseURL string
}

// Workout is the last workout since TreadLink started; ID is empty when there was none.
type Workout struct {
	ID        string
	State     string
	TraceRows int
}

// IsOver is false for the state finished: its trace grows until the belt stops.
func (w Workout) IsOver() bool {
	return w.State == "idle" || w.State == "stopped"
}

// Workout answers ErrNoWorkoutID when there is a trace without an id.
func (c *Client) Workout(ctx context.Context) (Workout, error) {
	content, err := c.get(ctx, statusPath)
	if err != nil {
		return Workout{}, err
	}
	var status statusResponse
	if err := json.Unmarshal(content, &status); err != nil {
		return Workout{}, fmt.Errorf("TreadLink %s: unknown response shape: %w", statusPath, err)
	}
	if status.Workout == nil {
		return Workout{}, fmt.Errorf("TreadLink %s: response without workout", statusPath)
	}
	return status.Workout.workout()
}

// Files returns the files of the last workout by name, all or none.
func (c *Client) Files(ctx context.Context) (map[string][]byte, error) {
	files := map[string][]byte{}
	for name, path := range filePaths {
		content, err := c.get(ctx, path)
		if err != nil {
			return nil, err
		}
		files[name] = content
	}
	return files, nil
}

func (c *Client) get(ctx context.Context, path string) ([]byte, error) {
	request, err := http.NewRequestWithContext(ctx, http.MethodGet, c.BaseURL+path, nil)
	if err != nil {
		return nil, fmt.Errorf("TreadLink %s: %w", path, err)
	}
	response, err := c.HTTP.Do(request)
	if err != nil {
		return nil, fmt.Errorf("TreadLink %s: %w", path, err)
	}
	defer response.Body.Close()
	if response.StatusCode != http.StatusOK {
		return nil, fmt.Errorf("TreadLink %s: HTTP %d", path, response.StatusCode)
	}
	content, err := readLimited(response.Body)
	if err != nil {
		return nil, fmt.Errorf("TreadLink %s: %w", path, err)
	}
	return content, nil
}

func readLimited(body io.Reader) ([]byte, error) {
	// One byte over the cap tells a too long response from one of exactly that length
	content, err := io.ReadAll(io.LimitReader(body, maxResponseBytes+1))
	if err != nil {
		return nil, err
	}
	if len(content) > maxResponseBytes {
		return nil, fmt.Errorf("response longer than %d bytes", maxResponseBytes)
	}
	return content, nil
}

type statusResponse struct {
	Workout *workoutDTO `json:"workout"`
}

type workoutDTO struct {
	ID        *string `json:"id"`
	State     string  `json:"state"`
	TraceRows int     `json:"trace_rows"`
}

func (d workoutDTO) workout() (Workout, error) {
	workout := Workout{State: d.State, TraceRows: d.TraceRows}
	if d.ID == nil {
		if d.TraceRows > 0 {
			return Workout{}, ErrNoWorkoutID
		}
		return workout, nil
	}
	if !workoutID.MatchString(*d.ID) {
		return Workout{}, fmt.Errorf("TreadLink %s: malformed workout id %q", statusPath, *d.ID)
	}
	workout.ID = *d.ID
	return workout, nil
}

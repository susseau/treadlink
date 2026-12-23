// Package garmin reads the training plan and workout steps of one account from Garmin Connect.
package garmin

import (
	"bytes"
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"net/http"
	"net/url"
)

// ErrUnauthorized means Garmin does not accept the token: 401 to a request, 400 or 401 to a
// refresh.
var ErrUnauthorized = errors.New("token rejected")

const (
	planPath    = "/graphql-gateway/graphql"
	workoutPath = "/workout-service/fbt-adaptive/"
	// Garmin answers in a few kilobytes; the cap only stops a runaway response
	maxResponseBytes = 1 << 20
)

// Client asks the Garmin Connect API of the mobile app.
type Client struct {
	HTTP     *http.Client
	APIURL   string
	TokenURL string
}

func NewClient() *Client {
	return &Client{
		HTTP:     http.DefaultClient,
		APIURL:   "https://connectapi.garmin.com",
		TokenURL: "https://diauth.garmin.com/di-oauth2-service/oauth/token",
	}
}

// PlanEntry is one day of the training plan.
type PlanEntry struct {
	Date        string
	WorkoutUUID string
	Sport       string
	IsRestDay   bool
}

// Workout holds the steps of all segments in the order of the response.
type Workout struct {
	Name               string
	EstimatedDurationS *float64
	Steps              []Step
}

// Step is a single step or a repeat group; a nil field has no value at Garmin.
type Step struct {
	Kind         string
	StepType     string
	EndCondition string
	TargetType   string
	EndValue     *float64
	TargetLow    *float64
	TargetHigh   *float64
	Iterations   *float64
	SkipLastRest *bool
	Steps        []Step
}

// Plan returns the entries of the week of date (YYYY-MM-DD), of all plans in response order.
func (c *Client) Plan(ctx context.Context, accessToken, date string) ([]PlanEntry, error) {
	const operation = "garmin plan"
	query := fmt.Sprintf(
		`query{trainingPlanScalar(calendarDate:%q, lang:"en-US", firstDayOfWeek:"monday")}`, date)
	payload, err := json.Marshal(map[string]string{"query": query})
	if err != nil {
		return nil, fmt.Errorf("%s: %w", operation, err)
	}
	request, err := http.NewRequestWithContext(ctx, http.MethodPost, c.APIURL+planPath, bytes.NewReader(payload))
	if err != nil {
		return nil, fmt.Errorf("%s: invalid request", operation)
	}
	request.Header.Set("Content-Type", "application/json")
	var response planResponse
	if err := c.fetch(operation, request, accessToken, &response); err != nil {
		return nil, err
	}
	if response.Data == nil {
		return nil, fmt.Errorf("%s: response without data", operation)
	}
	return response.entries(), nil
}

// Workout returns the steps of the adaptive plan workout uuid.
func (c *Client) Workout(ctx context.Context, accessToken, uuid string) (Workout, error) {
	const operation = "garmin workout"
	address := c.APIURL + workoutPath + url.PathEscape(uuid)
	request, err := http.NewRequestWithContext(ctx, http.MethodGet, address, nil)
	if err != nil {
		return Workout{}, fmt.Errorf("%s: invalid request", operation)
	}
	var response workoutResponse
	if err := c.fetch(operation, request, accessToken, &response); err != nil {
		return Workout{}, err
	}
	return response.workout(), nil
}

// fetch sends request with the access token and decodes a 200 answer into result.
func (c *Client) fetch(operation string, request *http.Request, accessToken string, result any) error {
	request.Header.Set("Authorization", "Bearer "+accessToken)
	return c.send(operation, request, result)
}

// send decodes a 200 answer into result. Its errors name only the operation and the status:
// response bodies, tokens and workout identifiers are private.
func (c *Client) send(operation string, request *http.Request, result any) error {
	setAppHeaders(request.Header)
	response, err := c.HTTP.Do(request)
	if err != nil {
		return fmt.Errorf("%s: %w", operation, withoutURL(err))
	}
	defer response.Body.Close()
	if response.StatusCode == http.StatusUnauthorized {
		return fmt.Errorf("%s: %w", operation, ErrUnauthorized)
	}
	if response.StatusCode != http.StatusOK {
		return statusError{operation: operation, status: response.StatusCode}
	}
	if err := json.NewDecoder(io.LimitReader(response.Body, maxResponseBytes)).Decode(result); err != nil {
		return fmt.Errorf("%s: unknown response shape: %w", operation, withoutURL(err))
	}
	return nil
}

// statusError is an answer with a status the client has no meaning for.
type statusError struct {
	operation string
	status    int
}

func (e statusError) Error() string {
	return fmt.Sprintf("%s: HTTP %d", e.operation, e.status)
}

// Garmin answered 200 to a trial request on a real account with exactly these headers.
func setAppHeaders(header http.Header) {
	header.Set("User-Agent", "GCM-Android-5.23")
	header.Set("X-Garmin-User-Agent",
		"com.garmin.android.apps.connectmobile/5.23; ; Google/sdk_gphone64_arm64/google; Android/33; Dalvik/2.1.0")
	header.Set("X-Garmin-Client-Platform", "Android")
	header.Set("X-App-Ver", "10861")
	header.Set("X-Lang", "en")
	header.Set("Accept", "application/json")
}

// withoutURL drops the request address from a network error, because it holds the workout
// identifier.
func withoutURL(err error) error {
	var withAddress *url.Error
	if errors.As(err, &withAddress) {
		return withAddress.Err
	}
	return err
}

type planResponse struct {
	Data *struct {
		TrainingPlanScalar *struct {
			Plans []struct {
				Entries []planEntryDTO `json:"workoutScheduleSummaries"`
			} `json:"trainingPlanWorkoutScheduleDTOS"`
		} `json:"trainingPlanScalar"`
	} `json:"data"`
}

type planEntryDTO struct {
	ScheduleDate string `json:"scheduleDate"`
	WorkoutUUID  string `json:"workoutUuid"`
	WorkoutType  string `json:"workoutType"`
	IsRestDay    bool   `json:"isRestDay"`
}

func (r planResponse) entries() []PlanEntry {
	entries := []PlanEntry{}
	if r.Data.TrainingPlanScalar == nil {
		return entries
	}
	for _, plan := range r.Data.TrainingPlanScalar.Plans {
		for _, entry := range plan.Entries {
			entries = append(entries, PlanEntry{
				Date:        entry.ScheduleDate,
				WorkoutUUID: entry.WorkoutUUID,
				Sport:       entry.WorkoutType,
				IsRestDay:   entry.IsRestDay,
			})
		}
	}
	return entries
}

type workoutResponse struct {
	WorkoutName             string   `json:"workoutName"`
	EstimatedDurationInSecs *float64 `json:"estimatedDurationInSecs"`
	WorkoutSegments         []struct {
		WorkoutSteps []stepDTO `json:"workoutSteps"`
	} `json:"workoutSegments"`
}

type stepDTO struct {
	Type     string `json:"type"`
	StepType struct {
		Key string `json:"stepTypeKey"`
	} `json:"stepType"`
	EndCondition struct {
		Key string `json:"conditionTypeKey"`
	} `json:"endCondition"`
	TargetType struct {
		Key string `json:"workoutTargetTypeKey"`
	} `json:"targetType"`
	EndConditionValue  *float64  `json:"endConditionValue"`
	TargetValueOne     *float64  `json:"targetValueOne"`
	TargetValueTwo     *float64  `json:"targetValueTwo"`
	NumberOfIterations *float64  `json:"numberOfIterations"`
	SkipLastRestStep   *bool     `json:"skipLastRestStep"`
	WorkoutSteps       []stepDTO `json:"workoutSteps"`
}

func (r workoutResponse) workout() Workout {
	workout := Workout{Name: r.WorkoutName, EstimatedDurationS: r.EstimatedDurationInSecs}
	for _, segment := range r.WorkoutSegments {
		workout.Steps = append(workout.Steps, steps(segment.WorkoutSteps)...)
	}
	return workout
}

func steps(sources []stepDTO) []Step {
	converted := make([]Step, 0, len(sources))
	for _, source := range sources {
		converted = append(converted, Step{
			Kind:         source.Type,
			StepType:     source.StepType.Key,
			EndCondition: source.EndCondition.Key,
			TargetType:   source.TargetType.Key,
			EndValue:     source.EndConditionValue,
			TargetLow:    source.TargetValueOne,
			TargetHigh:   source.TargetValueTwo,
			Iterations:   source.NumberOfIterations,
			SkipLastRest: source.SkipLastRestStep,
			Steps:        steps(source.WorkoutSteps),
		})
	}
	return converted
}

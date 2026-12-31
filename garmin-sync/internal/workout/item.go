// Package workout turns a Garmin workout into the steps the TreadLink device accepts.
package workout

import "encoding/json"

// Step is one heart rate range held for a time.
type Step struct {
	HRLow     int    `json:"hr_low"`
	HRHigh    int    `json:"hr_high"`
	DurationS int    `json:"duration_s"`
	Kind      string `json:"kind,omitempty"`
}

// Item is a step, or a group of steps when Repeat is above zero.
type Item struct {
	Step
	Repeat int
	Steps  []Step
}

// MarshalJSON writes a step or a group, never a mix: the device parser refuses an item that
// has fields of both.
func (i Item) MarshalJSON() ([]byte, error) {
	if i.Repeat > 0 {
		return json.Marshal(struct {
			Repeat int    `json:"repeat"`
			Steps  []Step `json:"steps"`
		}{i.Repeat, i.Steps})
	}
	return json.Marshal(i.Step)
}

// Values of RefusalError.Reason.
const (
	ReasonNoHRRange    = "no_hr_range"
	ReasonNotTimed     = "not_timed"
	ReasonTooShort     = "too_short"
	ReasonTooLong      = "too_long"
	ReasonTooManySteps = "too_many_steps"
	ReasonNoDetails    = "no_details"
	ReasonBadStructure = "bad_structure"
)

// RefusalError says why a Garmin workout cannot run on the device.
type RefusalError struct {
	Reason string
}

func (e RefusalError) Error() string {
	return "unsupported workout: " + e.Reason
}

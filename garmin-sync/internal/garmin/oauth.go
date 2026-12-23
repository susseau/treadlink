package garmin

import (
	"errors"
	"time"
)

// ErrLoginRequired means there is no usable token: it is missing or Garmin rejected it.
var ErrLoginRequired = errors.New("login required")

// Token is the Garmin Connect login of one account, as kept in the token file.
type Token struct {
	AccessToken  string    `json:"access_token"`
	RefreshToken string    `json:"refresh_token"`
	ClientID     string    `json:"client_id"`
	ExpiresAt    time.Time `json:"expires_at"`
	RefreshedAt  time.Time `json:"refreshed_at"`
}

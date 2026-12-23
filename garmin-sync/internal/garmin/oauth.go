package garmin

import (
	"context"
	"errors"
	"fmt"
	"net/http"
	"net/url"
	"strings"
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

// Refresh exchanges the refresh token of old for a new token. ErrUnauthorized means Garmin no
// longer accepts that refresh token.
func (c *Client) Refresh(ctx context.Context, old Token) (Token, error) {
	const operation = "garmin token refresh"
	form := url.Values{
		"grant_type":    {"refresh_token"},
		"client_id":     {old.ClientID},
		"refresh_token": {old.RefreshToken},
	}
	request, err := http.NewRequestWithContext(ctx, http.MethodPost, c.TokenURL, strings.NewReader(form.Encode()))
	if err != nil {
		return Token{}, fmt.Errorf("%s: invalid request", operation)
	}
	request.Header.Set("Content-Type", "application/x-www-form-urlencoded")
	// The mobile app is a public client: its identifier with an empty password
	request.SetBasicAuth(old.ClientID, "")
	var response refreshResponse
	if err := c.send(operation, request, &response); err != nil {
		return Token{}, asRejectedRefresh(err)
	}
	return response.token(operation, old, time.Now())
}

// asRejectedRefresh marks a 400 answer as a rejection: that is how Garmin refuses a refresh
// token that is used up or revoked.
func asRejectedRefresh(err error) error {
	var failed statusError
	if errors.As(err, &failed) && failed.status == http.StatusBadRequest {
		return fmt.Errorf("%w: %w", err, ErrUnauthorized)
	}
	return err
}

type refreshResponse struct {
	AccessToken  string `json:"access_token"`
	RefreshToken string `json:"refresh_token"`
	ExpiresIn    int    `json:"expires_in"`
}

// token builds the token answered at the moment answeredAt. Garmin may keep the refresh token of
// old, and then answers without one.
func (r refreshResponse) token(operation string, old Token, answeredAt time.Time) (Token, error) {
	if r.AccessToken == "" || r.ExpiresIn <= 0 {
		return Token{}, fmt.Errorf("%s: answer without access_token or expires_in", operation)
	}
	refreshToken := r.RefreshToken
	if refreshToken == "" {
		refreshToken = old.RefreshToken
	}
	return Token{
		AccessToken:  r.AccessToken,
		RefreshToken: refreshToken,
		ClientID:     old.ClientID,
		ExpiresAt:    answeredAt.Add(time.Duration(r.ExpiresIn) * time.Second),
		RefreshedAt:  answeredAt,
	}, nil
}

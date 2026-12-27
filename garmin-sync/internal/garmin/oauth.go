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

// loginClientID is the mobile app the login happens in; every token stays bound to it.
const loginClientID = "GARMIN_CONNECT_MOBILE_ANDROID_DI_2025Q2"

// Exchange turns the ticket of a login that returned to serviceURL into a token. A ticket works
// once, so a failed exchange needs a new login.
func (c *Client) Exchange(ctx context.Context, ticket, serviceURL string) (Token, error) {
	const operation = "garmin ticket exchange"
	form := url.Values{
		"grant_type":     {"https://connectapi.garmin.com/di-oauth2-service/oauth/grant/service_ticket"},
		"client_id":      {loginClientID},
		"service_ticket": {ticket},
		"service_url":    {serviceURL},
	}
	response, err := c.requestToken(ctx, operation, form)
	if err != nil {
		return Token{}, err
	}
	return response.token(operation, Token{ClientID: loginClientID}, time.Now())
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
	response, err := c.requestToken(ctx, operation, form)
	if err != nil {
		return Token{}, asRejectedRefresh(err)
	}
	return response.token(operation, old, time.Now())
}

// requestToken sends form to the token address on behalf of its client_id.
func (c *Client) requestToken(ctx context.Context, operation string, form url.Values) (tokenResponse, error) {
	request, err := http.NewRequestWithContext(ctx, http.MethodPost, c.TokenURL, strings.NewReader(form.Encode()))
	if err != nil {
		return tokenResponse{}, fmt.Errorf("%s: invalid request", operation)
	}
	request.Header.Set("Content-Type", "application/x-www-form-urlencoded")
	// The mobile app is a public client: its identifier with an empty password
	request.SetBasicAuth(form.Get("client_id"), "")
	var response tokenResponse
	if err := c.send(operation, request, &response); err != nil {
		return tokenResponse{}, err
	}
	return response, nil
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

type tokenResponse struct {
	AccessToken  string `json:"access_token"`
	RefreshToken string `json:"refresh_token"`
	ExpiresIn    int    `json:"expires_in"`
}

// token builds the token answered at the moment answeredAt. Garmin may keep the refresh token of
// old, and then answers without one.
func (r tokenResponse) token(operation string, old Token, answeredAt time.Time) (Token, error) {
	if r.AccessToken == "" || r.ExpiresIn <= 0 {
		return Token{}, fmt.Errorf("%s: answer without access_token or expires_in", operation)
	}
	refreshToken := r.RefreshToken
	if refreshToken == "" {
		refreshToken = old.RefreshToken
	}
	if refreshToken == "" {
		return Token{}, fmt.Errorf("%s: answer without refresh_token", operation)
	}
	return Token{
		AccessToken:  r.AccessToken,
		RefreshToken: refreshToken,
		ClientID:     old.ClientID,
		ExpiresAt:    answeredAt.Add(time.Duration(r.ExpiresIn) * time.Second),
		RefreshedAt:  answeredAt,
	}, nil
}

// Package token gives the service the Garmin token kept in a file.
package token

import (
	"encoding/json"
	"fmt"
	"os"

	"github.com/susseau/treadlink/garmin-sync/internal/garmin"
)

// File is the token file the login command writes.
type File struct {
	Path string
}

// Read answers ErrLoginRequired when the file has no usable token. Its errors never quote the file
// content, because it is the token.
func (f File) Read() (garmin.Token, error) {
	content, err := os.ReadFile(f.Path)
	if err != nil {
		return garmin.Token{}, fmt.Errorf("read token file: %w: %w", err, garmin.ErrLoginRequired)
	}
	var token garmin.Token
	if err := json.Unmarshal(content, &token); err != nil {
		return garmin.Token{}, fmt.Errorf("token file %s is not a token JSON: %w", f.Path, garmin.ErrLoginRequired)
	}
	if token.AccessToken == "" || token.RefreshToken == "" {
		return garmin.Token{}, fmt.Errorf("token file %s has no access_token or no refresh_token: %w",
			f.Path, garmin.ErrLoginRequired)
	}
	return token, nil
}

// Package token gives the service the Garmin token kept in a file.
package token

import (
	"encoding/json"
	"fmt"
	"os"
	"path/filepath"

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

// Replace writes renewed only while the file still holds the refresh token of old: a login made
// in the meantime wins, and is not an error. The new file takes the place of the old one in one
// step, so an interrupted write leaves the old token.
func (f File) Replace(old, renewed garmin.Token) error {
	temporaryPath, err := f.writeTemporary(renewed)
	if err != nil {
		return err
	}
	// After a rename nothing is left under this name
	defer os.Remove(temporaryPath)
	stored, err := f.Read()
	if err != nil {
		return err
	}
	if stored.RefreshToken != old.RefreshToken {
		return nil
	}
	if err := os.Rename(temporaryPath, f.Path); err != nil {
		return fmt.Errorf("replace token file: %w", err)
	}
	return nil
}

// writeTemporary returns the path of a file with renewed next to the token file, so the rename
// stays on one file system. os.CreateTemp gives it the mode 0600.
func (f File) writeTemporary(renewed garmin.Token) (string, error) {
	content, err := json.Marshal(renewed)
	if err != nil {
		return "", fmt.Errorf("encode token: %w", err)
	}
	temporary, err := os.CreateTemp(filepath.Dir(f.Path), ".token-*")
	if err != nil {
		return "", fmt.Errorf("create temporary token file: %w", err)
	}
	_, err = temporary.Write(content)
	if err == nil {
		err = temporary.Sync()
	}
	if closeErr := temporary.Close(); err == nil {
		err = closeErr
	}
	if err != nil {
		os.Remove(temporary.Name())
		return "", fmt.Errorf("write temporary token file: %w", err)
	}
	return temporary.Name(), nil
}

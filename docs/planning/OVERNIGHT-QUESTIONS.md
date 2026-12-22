# Overnight questions (Bert delegated a batch, 2026-12-21)

Bert is asleep: nothing below was asked in a prompt. Each question says what was done meanwhile (the safe default) so it can be changed.
Answer them one at a time when back; delete an entry once it is answered and acted on. Newest at the bottom.


## 1. Signing key (N-904b)
N-903 says the build host holds the package signing key, passphrase-protected, with one offline copy kept by you. The signing tool and its proof are built
(throwaway key only). I did NOT make the real key: the passphrase is yours.
- Make it now on the build VM (you type the passphrase), or wait until the release path (N-905) is closer? Default meanwhile: no real key, repo files unchanged
  (`gpgcheck=0`, disabled).
- For unattended release builds the passphrase must be readable by the signing step (`NISSE_SIGN_PASSFILE`, a file outside the repository on the build host). Is
  that acceptable, or do you want to unlock it by hand for each release (more work, safer)?

## 2. Repo host (N-905, N-904b)
`nisse-stable.repo` and `nisse-daily.repo` still say `REPO_HOST_TBD`. GitHub Pages or GitHub Releases (the roadmap says "verify size and rate limits")? Default
meanwhile: nothing published, nothing outward-facing done.

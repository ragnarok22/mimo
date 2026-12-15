# Security policy

## Report a vulnerability

Please report vulnerabilities privately. On [Mimo's security page](https://github.com/ragnarok22/mimo/security), choose **Report a vulnerability**. If that option is unavailable, email [sasuke.reinier@gmail.com](mailto:sasuke.reinier@gmail.com) with **Mimo security** in the subject.

Keep vulnerability details out of public issues, pull requests and comments.

Include what you can:

- The affected commit or version and where you saw the problem: desktop simulator, live Assist, personal firmware (`device.yaml`) or QR setup firmware (`factory.yaml`).
- What someone could access or change and what access they would need.
- Steps to reproduce with dummy data, relevant software or board versions and any workaround you found.

Omit real credentials, setup QR codes, voice recordings and personal firmware binaries. If you exposed a Home Assistant token, revoke it in your profile. Replace any other exposed credentials as well.

## Fixes and disclosure

Mimo is experimental. Security fixes target `main`; older snapshots have no maintained patch branches. The maintainer will review the report privately and coordinate disclosure with you so users have a chance to apply a fix or workaround.

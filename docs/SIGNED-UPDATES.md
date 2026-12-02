# Signed payload updates

Companion can verify and install an Ed25519 signed payload from USB or GitHub Releases. The release maintainer supplies the public key when building the Companion. Development builds without a public key display that signed updates are unavailable.

## Build and sign a release

1. Generate a release signing key with OpenSSL 3 using `openssl genpkey -algorithm Ed25519 -out private-ed25519.pem`. Keep the private key outside the repository and distribution packages.
2. Run `./tools/sign_update.ps1 -Payload AnyController.elf -PrivateKey /path/to/private-ed25519.pem -Sequence 1 -Output AnyController.xcpupdate`. Increase the sequence for each signed release. The tool prints the public key needed by the application build.
3. Build Companion with `./app/rebuild/build.ps1 -PayloadPath AnyController.elf -UpdatePublicKey <64 hex characters>`. Upload the signed file under the exact asset name `AnyController.xcpupdate` to the latest stable GitHub release.

## Install on PS4

In Installation press **L1** to download and authenticate the latest signed asset. For USB, copy `AnyController.xcpupdate` to the root of one drive and press **R1** instead. Review the signed release sequence, size and SHA-256, then press **Cross** to confirm. Companion verifies the bytes again before installation. The previous active payload becomes the Restore backup. Restart the payload after installation.

The release sequence in the local integrity manifest rejects old or repeated signed updates. Restoring an older local backup keeps the highest installed signed sequence. The manifest is local and can be altered by software with write access to the console. Keep the signing key under release maintainer control.

The format is a 16-byte header, ELF bytes, then the 64-byte Ed25519 signature over the header and ELF. The header consists of the eight bytes `XCPUPD1\n`, a little-endian unsigned 32-bit sequence, and a little-endian unsigned 32-bit ELF length. Accepted ELFs are at most 1 MiB. The signed update format is for the ELF. A Companion PKG still goes through Package Installer.

The network path uses HTTPS with server, hostname, date and trust-chain verification. Redirects are limited to the project's release URL and GitHub's release asset hosts. The network worker does not change installed files. The console's ability to validate GitHub's certificate chain still needs verification on hardware. USB updates use the same signing key and work without a network connection.

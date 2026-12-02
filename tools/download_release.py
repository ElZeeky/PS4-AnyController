"""Download a published AnyController asset over HTTPS and verify its GitHub digest."""
import argparse
import hashlib
import json
import re
import tempfile
from pathlib import Path
from urllib.error import URLError
from urllib.parse import unquote, urlsplit
from urllib.request import HTTPRedirectHandler, Request, build_opener

REPO = "ElZeeky/PS4-AnyController"
API = f"https://api.github.com/repos/{REPO}/releases/latest"
LIMITS = {"AnyController.elf": 1024 * 1024, "AnyController-Companion.pkg": 128 * 1024 * 1024}
DOWNLOAD_HOSTS = {"github.com", "release-assets.githubusercontent.com", "objects.githubusercontent.com"}


class ReleaseRedirect(HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        target = urlsplit(newurl)
        original = urlsplit(req.full_url)
        if (
            original.hostname == "api.github.com"
            or target.scheme != "https"
            or target.netloc not in DOWNLOAD_HOSTS
        ):
            raise ValueError("Unexpected download redirect")
        return super().redirect_request(req, fp, code, msg, headers, newurl)


def download(asset_name, directory):
    opener = build_opener(ReleaseRedirect())
    with opener.open(Request(API, headers={"Accept": "application/vnd.github+json"}), timeout=15) as response:
        metadata = response.read(1024 * 1024 + 1)
    if len(metadata) > 1024 * 1024:
        raise ValueError("Release response exceeds 1 MiB")
    release = json.loads(metadata)
    matches = [a for a in release["assets"] if a.get("name") == asset_name]
    if len(matches) != 1:
        raise ValueError(f"Latest release must contain exactly one {asset_name}")
    asset = matches[0]
    size = asset.get("size")
    digest = asset.get("digest")
    url = asset["browser_download_url"]
    parsed = urlsplit(url)
    path = unquote(parsed.path).split("/")
    tag = release["tag_name"]
    if (parsed.scheme != "https" or parsed.netloc != "github.com"
            or path != ["", "ElZeeky", "PS4-AnyController", "releases", "download", tag, asset_name]):
        raise ValueError("Release download URL does not match the requested asset")
    if type(size) is not int or not 0 < size <= LIMITS[asset_name]:
        raise ValueError("Unexpected asset size")
    if not isinstance(digest, str) or not re.fullmatch(r"sha256:[0-9a-fA-F]{64}", digest):
        raise ValueError("GitHub did not supply a valid SHA-256 digest")
    destination = directory / asset_name
    if destination.exists():
        raise FileExistsError(destination)
    with tempfile.TemporaryDirectory(dir=directory) as temporary:
        staged = Path(temporary) / asset_name
        actual, total = hashlib.sha256(), 0
        with opener.open(url, timeout=20) as response, staged.open("wb") as output:
            while chunk := response.read(65536):
                total += len(chunk)
                if total > size:
                    raise ValueError("Download exceeds advertised size")
                actual.update(chunk)
                output.write(chunk)
        if total != size or actual.hexdigest() != digest[7:].lower():
            raise ValueError("Downloaded asset does not match its published digest or size")
        # Using a hard link publishes the verified file without overwriting an
        # existing file, even if another download completes at the same time.
        destination.hardlink_to(staged)
    return tag, destination


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("asset", choices=LIMITS)
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()
    try:
        version, file = download(args.asset, args.directory)
    except (ValueError, OSError, URLError, KeyError, TypeError) as error:
        parser.exit(1, f"{error}\n")
    print(f"{version} verified: {file}")

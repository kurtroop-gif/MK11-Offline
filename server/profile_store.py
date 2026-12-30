"""Server-owned profile directories for one PS4. No writes to the console."""
import ftplib
import re
from pathlib import Path

HOME = "/user/home"
MARKER = ".mk11-profile"
DB_NAME = "profile.db"
DATABASES = (DB_NAME, "profile.stats.sqlite", "profile.sub.sqlite")
FILES = {name + suffix for name in DATABASES for suffix in ("", "-wal", "-shm", "-journal")}
FILES.add("profile.rejected.ag")


def home_name(uid):
    if not re.fullmatch(r"[1-9][0-9]{0,9}", uid) or int(uid) > 0xffffffff:
        raise ValueError("invalid PS4 user ID")
    return f"{int(uid):08x}"


def list_homes(ftp):
    names = set()
    for entry in ftp.nlst(HOME):
        name = entry.removeprefix(HOME + "/")
        if name in (".", ".."):
            continue
        if not re.fullmatch(r"[0-9A-Fa-f]{8}", name):
            raise ValueError("unexpected PS4 home listing")
        names.add(name.lower())
    return names


def confirmed_missing(host, current, managed):
    """Require two matching listings and individual directory checks before pruning."""
    with ftplib.FTP(timeout=3) as ftp:
        ftp.connect(host, 2121)
        ftp.login()
        homes = list_homes(ftp)
        if current not in homes:
            raise ValueError("active user missing from PS4 home listing")
        ftp.cwd(f"{HOME}/{current}")
        missing = managed - homes
        if not missing:
            return set()
        for name in missing:
            try:
                ftp.cwd(f"{HOME}/{name}")
            except ftplib.error_perm as exc:
                if not str(exc).startswith("550 "):
                    raise
            else:
                raise ValueError("incomplete PS4 home listing")
        if list_homes(ftp) != homes:
            raise ValueError("PS4 user list changed during check")
        return missing


class ProfileStore:
    """A UID is provisioned only on its first successful login."""

    def __init__(self, root, host, factory, log, prune=False):
        self.root = Path(root)
        self.host, self.factory, self.log, self.prune = host, factory, log, prune
        if self.root.is_symlink():
            raise ValueError("profile root must be a real directory")
        self.root.mkdir(mode=0o700, parents=True, exist_ok=True)

    def managed(self):
        result = set()
        for folder in self.root.iterdir():
            if not re.fullmatch("[0-9a-f]{8}", folder.name):
                continue
            marker = folder / MARKER
            if (folder.is_symlink() or not folder.is_dir() or marker.is_symlink()
                    or not marker.is_file() or marker.read_text() != folder.name):
                continue
            result.add(folder.name)
        return result

    def validate(self, folder):
        for entry in folder.iterdir():
            if (entry.name not in FILES | {MARKER} or entry.is_symlink()
                    or not entry.is_file() or entry.stat().st_nlink != 1):
                raise ValueError("unexpected file in managed profile")

    def select(self, uid, busy):
        name = home_name(uid)
        managed = self.managed()
        candidates = managed - {home_name(key) for key in busy} if self.prune else set()
        missing = confirmed_missing(self.host, name, candidates)
        folder = self.root / name
        created = name not in managed
        if created:
            folder.mkdir(mode=0o700)  # Never adopt an existing unmarked directory.
            (folder / MARKER).write_text(name)
        self.validate(folder)
        profile = self.factory(uid, folder / DB_NAME)
        if created:
            self.log("PROFILE created\n")
        for old in sorted((missing & candidates) - {name}):
            target = self.root / old
            try:
                self.validate(target)
                for entry in target.iterdir():
                    if entry.name in FILES:
                        entry.unlink()
                (target / MARKER).unlink()
                target.rmdir()
            except (OSError, ValueError) as exc:
                self.log(f"PROFILE cleanup deferred ({type(exc).__name__})\n")
            else:
                self.log("PROFILE removed\n")
        return profile

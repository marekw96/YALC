import argparse
from datetime import datetime
import os
import subprocess


def run_git(repo_dir: str, args: list[str]) -> str | None:
    try:
        result = subprocess.run(
            ["git", "-C", repo_dir, *args],
            capture_output=True,
            text=True,
            check=True,
            timeout=5,
        )
        return result.stdout.strip()
    except (subprocess.SubprocessError, OSError):
        return None


def get_git_commit(repo_dir: str) -> tuple[str, str]:
    short_hash = run_git(repo_dir, ["rev-parse", "--short", "HEAD"])
    full_hash = run_git(repo_dir, ["rev-parse", "HEAD"])
    if not short_hash:
        return "unknown", "unknown"

    dirty_output = run_git(repo_dir, ["status", "--porcelain", "--untracked-files=no"])
    is_dirty = bool(dirty_output)
    suffix = "-dirty" if is_dirty else ""
    return f"{short_hash}{suffix}", f"{full_hash or short_hash}{suffix}"


def get_git_tag(repo_dir: str) -> str:
    tags_at_head = run_git(repo_dir, ["tag", "--points-at", "HEAD"])
    if tags_at_head:
        return ", ".join(line.strip() for line in tags_at_head.splitlines() if line.strip())

    described = run_git(repo_dir, ["describe", "--tags"])
    if described:
        return described

    return "none"


def escape_cpp_string(value: str) -> str:
    return (
        value.replace("\\", "\\\\")
        .replace('"', '\\"')
        .replace("\n", "\\n")
        .replace("\r", "\\r")
    )


def main() -> None:
    parser = argparse.ArgumentParser(
        prog="generate_build_info",
        description="Generate BuildInfo.hpp with build timestamp, git tag, and commit hash.",
    )
    parser.add_argument("output", help="Output .hpp file path")
    parser.add_argument(
        "--repo-dir",
        default=".",
        help="Git repository directory (default: current directory)",
    )
    args = parser.parse_args()

    build_time = datetime.now().astimezone().strftime("%Y-%m-%d %H:%M:%S %z")
    git_tag = get_git_tag(args.repo_dir)
    git_commit, git_commit_full = get_git_commit(args.repo_dir)

    output_dir = os.path.dirname(os.path.abspath(args.output))
    if output_dir:
        os.makedirs(output_dir, exist_ok=True)

    content = (
        "#pragma once\n"
        "\n"
        "namespace BuildInfo {\n"
        f'inline constexpr const char* TIME = "{escape_cpp_string(build_time)}";\n'
        f'inline constexpr const char* GIT_TAG = "{escape_cpp_string(git_tag)}";\n'
        f'inline constexpr const char* GIT_COMMIT = "{escape_cpp_string(git_commit)}";\n'
        f'inline constexpr const char* GIT_COMMIT_FULL = "{escape_cpp_string(git_commit_full)}";\n'
        "} // namespace BuildInfo\n"
    )

    with open(args.output, "w", encoding="utf-8") as output_file:
        output_file.write(content)


if __name__ == "__main__":
    main()

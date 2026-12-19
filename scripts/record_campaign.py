"""Record the deterministic K-Range playthrough. Requires ffmpeg on PATH."""
import argparse
import pathlib
import subprocess
import tempfile


def record(build, movie):
    build = build.resolve()
    movie = movie.resolve()
    movie.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="impulse-audio-") as work:
        subprocess.run([build / "audio_tests.exe", "--campaign-audio"], cwd=work, check=True)
        with subprocess.Popen([build / "ImpulseBank.exe", "--record-campaign"],
                              stdout=subprocess.PIPE) as game:
            try:
                subprocess.run([
                    "ffmpeg", "-hide_banner", "-loglevel", "error", "-n",
                    "-f", "rawvideo", "-pixel_format", "rgba", "-video_size", "1600x900",
                    "-framerate", "30", "-i", "pipe:0", "-i", "campaign.wav",
                    "-c:v", "libx264", "-threads", "6", "-preset", "veryfast", "-crf", "17",
                    "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "224k",
                    "-movflags", "+faststart", movie
                ], cwd=work, stdin=game.stdout, check=True)
            finally:
                game.stdout.close()
            if game.wait():
                raise RuntimeError("The campaign did not finish. Check error.log in the game directory.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=pathlib.Path, help="directory with the two executables")
    parser.add_argument("movie", type=pathlib.Path, help="new .mp4 output path")
    args = parser.parse_args()
    record(args.build, args.movie)

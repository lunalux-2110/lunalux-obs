# LAT-02: the other machines of a machine-to-machine latency run.
# Sourced by scripts/lat02-budget.sh and scripts/obs10-latency-look.sh.
#
# Latency is measured with the sender on one box and the wall on another
# (2026-09-26: one fanless M2 doing pattern, OBS and wall skews the number).
# These say where a host keeps its scratch folder, its installed tools and
# its codecs, and which of its interfaces is on the media network
# (10.0.0.0/24). Nothing here installs anything: a run uses each host's
# installed pattern and wall, from a scratch folder it removes afterwards.
#
# lab-brat refuses multicast to a process whose ssh session has gone (its
# Local Network privacy), so whatever a script starts there runs inside a
# held ssh session, and it has no python3.

LAT02_SSH=(ssh -o BatchMode=yes -o ConnectTimeout=10 -o ServerAliveInterval=15)

lat02_os() { "${LAT02_SSH[@]}" "$1" uname -s; }

# The scratch folder, relative to the host's home: the Linux dev-box layout
# (LX-08) on Linux, a top-level folder on a Mac.
lat02_remote_dir() {
    case "$(lat02_os "$1")" in
        Linux) echo "lunalux/scratch/$2" ;;
        *) echo "$2" ;;
    esac
}

lat02_remote_bin() {
    case "$(lat02_os "$1")" in
        Linux) echo ".local/bin" ;;
        *) echo "Applications/LunaLux/bin" ;;
    esac
}

lat02_remote_codecs() {
    case "$(lat02_os "$1")" in
        Linux) echo ".local/share/lunalux/codecs" ;;
        *) echo "Library/Application Support/LunaLux/codecs" ;;
    esac
}

# The host's interface on the media network, or nothing.
lat02_remote_iface() {
    "${LAT02_SSH[@]}" "$1" "ifconfig 2>/dev/null | awk '/^[a-z]/{i=\$1} /inet 10\\.0\\.0\\./{sub(\":\",\"\",i); print i; exit}'; ip -br addr 2>/dev/null | awk '/ 10\\.0\\.0\\./{print \$1; exit}'" | head -1
}

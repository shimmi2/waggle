#!/bin/bash
# =====================================================================
#  install.sh — deploying the library to three separate domains
#
#  This is the serious route. Compared with the web installer it:
#
#    * copies the code into THREE docroots, so the layers are really
#      separated and the backend API is not reachable from the internet;
#    * creates a runtime database account that may ONLY read and write
#      data — no DDL, because the running app has no business changing
#      the structure;
#    * turns off the unsafe-installation flag;
#    * prints directives for Apache and nginx with the paths filled in;
#    * by design cannot be run from web hosting, because it is shell.
#
#  The credentials used to create the schema are written NOWHERE. Only
#  the runtime account gets into the configuration.
#
#  Usage:
#    ./install.sh --conf=deploy.conf
#    ./install.sh --app-dir=… --bff-dir=… --api-dir=… \
#                 --app-url=… --bff-url=… --api-url=… \
#                 --db-name=… --prov-user=root [--prov-pass=…] \
#                 --admin-login=admin [--profile=city|small] [--force]
#
#  The --conf file is plain shell: APP_DIR=..., BFF_URL=... and so on.
# =====================================================================

set -u
SRC="$(cd "$(dirname "$0")" && pwd)"

APP_DIR=; BFF_DIR=; API_DIR=
APP_URL=; BFF_URL=; API_URL=
DB_HOST=localhost; DB_NAME=library; DB_RUNTIME_USER=library; DB_RUNTIME_PASS=
PROV_USER=root; PROV_PASS=
ADMIN_LOGIN=admin; ADMIN_PASS=
REDIS_HOST=; CACHE_DIR=/dev/shm/library-sessions
PROFILE=city; FORCE=0

for a in "$@"; do
  case "$a" in
    --conf=*)        . "${a#*=}" ;;
    --app-dir=*)     APP_DIR="${a#*=}" ;;
    --bff-dir=*)     BFF_DIR="${a#*=}" ;;
    --api-dir=*)     API_DIR="${a#*=}" ;;
    --app-url=*)     APP_URL="${a#*=}" ;;
    --bff-url=*)     BFF_URL="${a#*=}" ;;
    --api-url=*)     API_URL="${a#*=}" ;;
    --db-host=*)     DB_HOST="${a#*=}" ;;
    --db-name=*)     DB_NAME="${a#*=}" ;;
    --prov-user=*)   PROV_USER="${a#*=}" ;;
    --prov-pass=*)   PROV_PASS="${a#*=}" ;;
    --admin-login=*) ADMIN_LOGIN="${a#*=}" ;;
    --redis-host=*)  REDIS_HOST="${a#*=}" ;;
    --cache-dir=*)   CACHE_DIR="${a#*=}" ;;
    --profile=*)     PROFILE="${a#*=}" ;;
    --force)         FORCE=1 ;;
    -h|--help)       sed -n '2,31p' "$0"; exit 0 ;;
    *) echo "unknown option: $a" >&2; exit 2 ;;
  esac
done

die() { echo "  !! $*" >&2; exit 1; }
say() { echo "  $*"; }

# ---- checks --------------------------------------------------------
for v in APP_DIR BFF_DIR API_DIR APP_URL BFF_URL API_URL; do
  [ -n "${!v}" ] || die "missing --$(echo "$v" | tr 'A-Z_' 'a-z-')"
done
[[ "$DB_NAME" =~ ^[A-Za-z0-9_]+$ ]] || die "the database name may contain only letters, digits and underscore"
command -v php   >/dev/null || die "php is not in PATH"
command -v mysql >/dev/null || die "mysql is not in PATH"
php -r 'exit(PHP_VERSION_ID >= 80100 ? 0 : 1);' || die "PHP 8.1 or newer is required"
php -m | grep -qx pdo_mysql || die "the pdo_mysql extension is missing"
php -m | grep -qx curl      || die "the curl extension is missing (the BFF calls the API with it)"

# Three different paths are the whole point of this variant.
if [ "$APP_DIR" = "$BFF_DIR" ] || [ "$BFF_DIR" = "$API_DIR" ] || [ "$APP_DIR" = "$API_DIR" ]; then
  die "two targets point to the same directory — then the layers are not separated, and install.php is for that"
fi
for d in "$APP_DIR" "$BFF_DIR" "$API_DIR"; do
  [ -d "$d" ] || die "directory does not exist: $d"
  if [ -n "$(ls -A "$d" 2>/dev/null)" ] && [ "$FORCE" = 0 ]; then
    die "directory is not empty: $d (overwrite with --force, but look at what is in it)"
  fi
done

# ---- passwords -----------------------------------------------------
if [ -z "$PROV_PASS" ]; then read -r -s -p "  password of account $PROV_USER (to create the schema): " PROV_PASS; echo; fi
if [ -z "$ADMIN_PASS" ]; then
  read -r -s -p "  password of admin ${ADMIN_LOGIN} (min. 8 characters): " ADMIN_PASS; echo
  [ "${#ADMIN_PASS}" -ge 8 ] || die "the admin password is too short"
fi
# We make the runtime password ourselves. The user never needs to see or know it.
[ -n "$DB_RUNTIME_PASS" ] || DB_RUNTIME_PASS="$(php -r 'echo bin2hex(random_bytes(18));')"

MY="mysql -h $DB_HOST -u $PROV_USER -p$PROV_PASS"
$MY -e "SELECT 1" >/dev/null 2>&1 || die "cannot connect to the database with those credentials"

echo
say "=== 1/6 database ==="
$MY -e "CREATE DATABASE IF NOT EXISTS \`$DB_NAME\` CHARACTER SET utf8mb4" || die "cannot create the database"
for f in 01-schema 02-catalog 03-books 04-users; do
  $MY "$DB_NAME" < "$SRC/sql/$f.sql" || die "$f.sql failed to load"
  say "$f.sql"
done

say "=== 2/6 runtime account (no DDL) ==="
$MY -e "
CREATE USER IF NOT EXISTS '$DB_RUNTIME_USER'@'localhost' IDENTIFIED BY '$DB_RUNTIME_PASS';
ALTER USER '$DB_RUNTIME_USER'@'localhost' IDENTIFIED BY '$DB_RUNTIME_PASS';
REVOKE ALL PRIVILEGES, GRANT OPTION FROM '$DB_RUNTIME_USER'@'localhost';
GRANT SELECT, INSERT, UPDATE, DELETE ON \`$DB_NAME\`.* TO '$DB_RUNTIME_USER'@'localhost';
FLUSH PRIVILEGES;" || die "cannot create the runtime account"
say "$DB_RUNTIME_USER@localhost may only SELECT/INSERT/UPDATE/DELETE on $DB_NAME"

say "=== 3/6 admin and sample data ==="
php -r '
$db = new PDO("mysql:host=".$argv[1].";dbname=".$argv[2].";charset=utf8mb4", $argv[3], $argv[4],
              [PDO::ATTR_ERRMODE => PDO::ERRMODE_EXCEPTION]);
$db->prepare("INSERT INTO users (us_login,us_password,us_name,us_acl) VALUES (?,?,?,?)")
   ->execute([$argv[5], password_hash($argv[6], PASSWORD_DEFAULT), "Administrator",
              "rent_books,see_all_rentals,see_statistics,manage_books,manage_users,use_agent"]);
' "$DB_HOST" "$DB_NAME" "$PROV_USER" "$PROV_PASS" "$ADMIN_LOGIN" "$ADMIN_PASS" || die "the admin was not created"
say "admin $ADMIN_LOGIN"

if [ "$PROFILE" = "city" ]; then DAYS=3650; COPIES=6; READERS=400; else DAYS=730; COPIES=1; READERS=40; fi
php "$SRC/sql/gen-rentals.php" --dsn="mysql:host=$DB_HOST;dbname=$DB_NAME" \
    --user="$PROV_USER" --pass="$PROV_PASS" --days=$DAYS --copies=$COPIES --readers=$READERS \
    || die "the sample data were not generated"

say "=== 4/6 code into three directories ==="
# Sample configurations are not copied into the deployment. Nothing in
# them is secret, but they are a needless hint about the structure and
# useless after installation.
cp -r "$SRC/api/." "$API_DIR/" && rm -f "$API_DIR/config.inc" "$API_DIR/config.example.inc"
cp -r "$SRC/bff/." "$BFF_DIR/" && rm -f "$BFF_DIR/config.inc" "$BFF_DIR/config.example.inc"
cp -r "$SRC/app/." "$APP_DIR/" && rm -f "$APP_DIR/config.js" "$APP_DIR/config.example.js"
mkdir -p "$API_DIR/../cronjobs" 2>/dev/null
cp "$SRC/cronjobs/cleaner.php" "$API_DIR/../cronjobs/" 2>/dev/null \
  && say "cleaner.php next to the API (outside the docroot)" \
  || cp "$SRC/cronjobs/cleaner.php" "$API_DIR/cleaner.php"
say "api → $API_DIR"; say "bff → $BFF_DIR"; say "app → $APP_DIR"

say "=== 5/6 configuration ==="
php -r '
[$_, $sab, $cil, $json] = $argv;
$t = file_get_contents($sab);
foreach (json_decode($json, true) as $k => $v)
    $t = preg_replace_callback("/define\(\x27" . preg_quote($k, "/") . "\x27,\s*[^)]*\)/",
                      fn() => "define(\x27$k\x27, " . var_export($v, true) . ")", $t, 1);
file_put_contents($cil, $t);
' "$SRC/api/config.example.inc" "$API_DIR/config.inc" "$(php -r '
echo json_encode(["DB_DSN"=>"mysql:host=".$argv[1].";dbname=".$argv[2].";charset=utf8mb4",
 "DB_USER"=>$argv[3],"DB_PASS"=>$argv[4],"REDIS_HOST"=>$argv[5],"BFF_URL"=>rtrim($argv[6],"/"),
 "UNSAFE_DEMO"=>false,"FW_DEBUG"=>false]);' "$DB_HOST" "$DB_NAME" "$DB_RUNTIME_USER" "$DB_RUNTIME_PASS" "$REDIS_HOST" "$BFF_URL")"

php -r '
[$_, $sab, $cil, $json] = $argv;
$t = file_get_contents($sab);
foreach (json_decode($json, true) as $k => $v)
    $t = preg_replace_callback("/define\(\x27" . preg_quote($k, "/") . "\x27,\s*[^)]*\)/",
                      fn() => "define(\x27$k\x27, " . var_export($v, true) . ")", $t, 1);
file_put_contents($cil, $t);
' "$SRC/bff/config.example.inc" "$BFF_DIR/config.inc" "$(php -r '
echo json_encode(["API_URL"=>rtrim($argv[1],"/"),"FRONTEND_URL"=>rtrim($argv[2],"/"),
 "BFF_CACHE_DIR"=>$argv[3],"PUSH_SECRET"=>bin2hex(random_bytes(32)),"UNSAFE_DEMO"=>false,"FW_DEBUG"=>false]);' "$API_URL" "$APP_URL" "$CACHE_DIR")"

printf "window.LIB_BFF_URL = '%s/';\n" "$(echo "$BFF_URL" | sed 's:/*$::')" > "$APP_DIR/config.js"
chmod 640 "$API_DIR/config.inc" "$BFF_DIR/config.inc"
mkdir -p "$CACHE_DIR" 2>/dev/null && chmod 700 "$CACHE_DIR"
say "three configurations, unsafe-installation flag off, FW_DEBUG off"

say "=== 6/6 verification ==="
for u in "$API_URL/?fn=ping" "$BFF_URL/"; do
  k=$(curl -s -o /dev/null -w '%{http_code}' -m 8 "$u" 2>/dev/null)
  [ "$k" = "200" ] && say "$u → 200" || say "!! $u → ${k:-unreachable} (check the vhost)"
done
# This is the most likely reason it will not work for someone.
if ! php -r '
$c=curl_init(rtrim($argv[1],"/")."/?fn=ping");
curl_setopt_array($c,[CURLOPT_RETURNTRANSFER=>1,CURLOPT_TIMEOUT=>8]);
$r=curl_exec($c); exit($r !== false && strpos((string)$r,"pong") !== false ? 0 : 1);' "$API_URL"; then
  echo
  die "The BFF cannot reach the API ($API_URL). The app will not run without it.
     Check: is that name reachable from this machine? Does the hosting
     forbid outgoing HTTP? Sometimes API_URL on 127.0.0.1 with a Host
     header helps."
fi

cat <<DONE

  Done.

  Application:  $APP_URL
  Admin:        $ADMIN_LOGIN

  TWO THINGS REMAIN TO BE DONE BY HAND.

  1) Forbid on the web server what must not be public. For Apache:

     <FilesMatch "\.inc\$">
         Require all denied
     </FilesMatch>
     <FilesMatch "^\.">
         Require all denied
     </FilesMatch>

     For nginx in the server block — MIND the order, this must come BEFORE
     the block that sends .php to PHP-FPM, otherwise .inc is caught as PHP:

     location ~ \.inc\$   { return 403; }
     location ~ /\.       { return 403; }
     location ~ \.php\$ {
         include snippets/fastcgi-php.conf;
         fastcgi_pass unix:/run/php/php8.4-fpm.sock;
     }

     Then VERIFY it, do not rely on it:
     curl -o /dev/null -w '%{http_code}\n' $API_URL/config.inc
     It must return 403. If it returns 200, you are serving the database password.

  2) Cleanup cron — needed ONLY when you do not have Redis:

     */5 * * * * /usr/bin/php $API_DIR/../cronjobs/cleaner.php --quiet

  This installer does not set up push via nchan. The app works without
  it, only the statistics show no percentages. The configuration is in
  nginx-nchan.conf.example next to the framework.

  The AI assistant (chat, agent, MCP server) is off. Turning it on is a
  separate procedure — copy mcp/ next to the BFF, nchan, Stanban — see
  docs/en/19-ai-deployment.md.

DONE

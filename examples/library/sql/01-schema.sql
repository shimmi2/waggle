-- =====================================================================
--  Library — schema
--
--  Conventions worth keeping in the tables you add too:
--
--    * A two-letter prefix per table (us_, bo_, re_). In every JOIN you
--      see at a glance where a column comes from, and you never need an
--      alias just to avoid a name clash.
--    * Money is DECIMAL, never FLOAT. On FLOAT the cents drift apart when
--      summing and nobody finds it afterwards.
--    * Permissions are ROWS in a list, not ENUM or SET. Adding a
--      permission must be an INSERT, never ALTER TABLE — otherwise every
--      new feature means a migration on the users table.
--    * utf8mb4, because utf8 in MySQL is not utf8 and cannot do emoji.
-- =====================================================================

SET NAMES utf8mb4;

-- -------------------------------------------------------------- people

CREATE TABLE users (
    us_id          INT AUTO_INCREMENT PRIMARY KEY,
    us_login       VARCHAR(64)  NOT NULL,
    us_password    VARCHAR(255) NOT NULL DEFAULT '',
    -- The hash type exists ONLY for migrating old systems. A new password
    -- is always 'bcrypt' via password_hash(); 'plain' is there so that a
    -- database from the nineties can be imported and rehashed at the
    -- first successful login.
    us_pwcrypttype ENUM('bcrypt','plain') NOT NULL DEFAULT 'bcrypt',
    us_name        VARCHAR(128) NOT NULL DEFAULT '',
    us_phone       VARCHAR(32)  NOT NULL DEFAULT '',
    us_email       VARCHAR(128) NOT NULL DEFAULT '',
    us_note        TEXT,
    -- A comma-separated list of keys from acls, e.g. 'rent_books,management'.
    -- The query for holders of a right is FIND_IN_SET(); up to tens of
    -- thousands of users that is enough. If it ever hurts, a junction
    -- table is added ONLY THEN, and the list is already in place.
    us_acl         VARCHAR(255) NOT NULL DEFAULT '',
    us_created     DATETIME     NOT NULL DEFAULT CURRENT_TIMESTAMP,
    UNIQUE KEY us_login (us_login),
    KEY us_name (us_name)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

-- The permission list. It serves two purposes: it draws the checkboxes
-- in user management and validates what may be stored in users.us_acl.
CREATE TABLE acls (
    ac_key         VARCHAR(32)  NOT NULL PRIMARY KEY,
    ac_name        VARCHAR(64)  NOT NULL,
    ac_description VARCHAR(255) NOT NULL DEFAULT '',
    ac_sort        INT          NOT NULL DEFAULT 0
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

-- --------------------------------------------------------------- books

CREATE TABLE genres (
    ge_id          INT AUTO_INCREMENT PRIMARY KEY,
    ge_name        VARCHAR(64)  NOT NULL,
    ge_description VARCHAR(255) NOT NULL DEFAULT '',
    UNIQUE KEY ge_name (ge_name)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE books (
    bo_id          INT AUTO_INCREMENT PRIMARY KEY,
    bo_name        VARCHAR(255)  NOT NULL,
    bo_author      VARCHAR(128)  NOT NULL DEFAULT '',
    bo_genre       INT           NOT NULL DEFAULT 0,
    bo_year        SMALLINT      NOT NULL DEFAULT 0,
    -- The number of copies the library owns. How many are free right now
    -- is not kept in a column but computed from rentals — otherwise the
    -- two numbers drift apart at the first bug and never match again.
    bo_count       SMALLINT      NOT NULL DEFAULT 1,
    bo_price       DECIMAL(10,2) NOT NULL DEFAULT 0.00,
    bo_description TEXT,
    KEY bo_name (bo_name),
    KEY bo_author (bo_author),
    KEY bo_genre (bo_genre)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

-- ------------------------------------------------------------- rentals

-- A journal of operations, not a state. One row = one rental or one
-- return. The current state is computed from it; the other way round
-- would not work and the history would be missing exactly where a
-- complaint needs it.
CREATE TABLE rentals (
    re_id                  INT AUTO_INCREMENT PRIMARY KEY,
    re_user                INT NOT NULL,
    re_book                INT NOT NULL,
    re_operation           ENUM('rent','return') NOT NULL,
    -- On a return it points to the rental it closes. On a rental it is NULL.
    --
    -- Without this column a pair can be found only by (book, user) and
    -- the order of dates — and that cannot be indexed. The query "how long
    -- was the book held" then searches a billion combinations over a
    -- quarter of a million rows and never ends. With it, it is a join on
    -- the primary key.
    --
    -- Likewise "what is out right now": a rental no return points to.
    -- A LEFT JOIN through an index, not a correlated subquery.
    re_rent_id             INT DEFAULT NULL,
    -- Is this rental closed already? Valid only on a 'rent' row.
    --
    -- Yes, it is denormalisation, and yes, I refused availability in a
    -- column. The difference matters: availability is a COUNT ACROSS ROWS
    -- and drifts at the first bug, whereas this is a FACT ABOUT THE SAME
    -- ROW, written in the same transaction as the return. It has no way
    -- to drift.
    --
    -- Why: without it "what is out right now" must ask through a self join
    --   LEFT JOIN rentals z ON z.re_rent_id = r.re_id WHERE z.re_id IS NULL
    -- and that is in six places of the app. With the flag it is one index
    -- (re_open) and a type=ref plan, instead of joining the table to itself.
    --
    -- Honestly: on a quarter of a million rows BOTH are equally fast, 17 ms
    -- against 21 ms. So the flag is not here for performance at this size,
    -- but for simpler queries and because the cost of the self join grows
    -- with the number of returns, while the cost of the flag does not.
    re_returned            TINYINT NOT NULL DEFAULT 0,
    re_date                DATETIME NOT NULL,
    re_price               DECIMAL(10,2) NOT NULL DEFAULT 0.00,
    re_allowed_return_date DATE DEFAULT NULL,
    re_note                VARCHAR(255) NOT NULL DEFAULT '',
    -- The indexes are composed so that the questions the app asks most
    -- often are answered from the index without lookups:
    --   "what does this reader have out"      re_user
    --   "how many copies of this book are out" re_book
    --   "what is out, newest first"            re_open
    KEY re_user (re_user, re_returned, re_date),
    KEY re_book (re_book, re_returned, re_date),
    KEY re_open (re_operation, re_returned, re_date),
    KEY re_overdue (re_returned, re_allowed_return_date),
    KEY re_date (re_date),
    KEY re_rent_id (re_rent_id)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

-- --------------------------------------------------- runtime tables

-- Sessions, when there is no Redis. The backend touches it from a single
-- module (api_session.inc), so it can be swapped for Redis without
-- changing the rest of the app.
CREATE TABLE sessions (
    se_key     CHAR(64)  NOT NULL PRIMARY KEY,
    se_us_id   INT       NOT NULL,
    se_data    TEXT      NOT NULL,
    se_created DATETIME  NOT NULL DEFAULT CURRENT_TIMESTAMP,
    se_touched DATETIME  NOT NULL DEFAULT CURRENT_TIMESTAMP,
    KEY se_touched (se_touched)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

-- Failed logins. Two keys: 'ip:1.2.3.4' and 'user:name'.
--
-- By IP alone it does not work, because a whole company or a whole mobile
-- operator sits behind one address. By name alone it is worse than
-- nothing, because an attacker fails five times on 'admin' and locks out
-- the rightful user. Hence both separately — and an account is NEVER
-- locked permanently, only refused within a time window.
CREATE TABLE login_fails (
    lf_id   INT AUTO_INCREMENT PRIMARY KEY,
    lf_key  VARCHAR(64) NOT NULL,
    lf_when DATETIME    NOT NULL DEFAULT CURRENT_TIMESTAMP,
    KEY lf_key (lf_key, lf_when)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

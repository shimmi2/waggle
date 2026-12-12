-- =====================================================================
--  Users — sample data
--
--  NOTE: all accounts here are created with an EMPTY password, i.e. they
--  cannot log in. password_verify() against an empty hash always fails,
--  so this file by itself creates no way in.
--
--  The installer creates the admin with a password. The installer also
--  sets demo passwords for the sample accounts, and only when you
--  explicitly ask — in the web (unsafe) variant it is preselected, in the
--  shell one it is not.
--
--  Staff and readers are THE SAME users. They differ only in permissions,
--  and that is the whole point: no two login screens, no two apps, just
--  different menu content and different data filtering.
--
--  The names are Czech — Waggle was developed in the Czech Republic.
-- =====================================================================

SET NAMES utf8mb4;

INSERT INTO users (us_login, us_password, us_name, us_phone, us_email, us_acl, us_note) VALUES
 -- staff
 -- The only staff member allowed into the catalogue. The difference from
 -- Dvořák is one word in us_acl and nothing else — that is the point.
 ('hlavata','', 'Jana Hlavatá',   '605 112 233', 'hlavata@library.example',
  'rent_books,see_all_rentals,see_statistics,manage_books', 'Head of the lending desk.'),
 ('dvorak','',  'Petr Dvořák',    '605 445 566', 'dvorak@library.example',
  'rent_books,see_all_rentals,see_statistics', 'Afternoon shift.'),
 -- readers, without a single permission
 ('novakova','','Eva Nováková',   '606 201 301', 'eva.novakova@example.com',  '', ''),
 ('svoboda','', 'Tomáš Svoboda',  '606 202 302', 'tomas.svoboda@example.com', '', ''),
 ('cerna','',   'Lucie Černá',    '606 203 303', 'lucie.cerna@example.com',   '', ''),
 ('prochazka','','Jan Procházka', '606 204 304', 'jan.prochazka@example.com', '', 'Returns at the last minute.'),
 ('kucerova','','Marie Kučerová', '606 205 305', 'marie.kucerova@example.com','', ''),
 ('vesely','',  'Martin Veselý',  '606 206 306', 'martin.vesely@example.com', '', ''),
 ('horakova','','Anna Horáková',  '606 207 307', 'anna.horakova@example.com', '', ''),
 ('nemec','',   'Josef Němec',    '606 208 308', 'josef.nemec@example.com',   '', ''),
 ('pokorna','', 'Tereza Pokorná', '606 209 309', 'tereza.pokorna@example.com','', ''),
 ('marek','',   'Filip Marek',    '606 210 310', 'filip.marek@example.com',   '', 'A student, borrows five at a time.'),
 ('bartosova','','Klára Bartošová','606 211 311','klara.bartosova@example.com','', ''),
 ('urban','',   'David Urban',    '606 212 312', 'david.urban@example.com',   '', '');

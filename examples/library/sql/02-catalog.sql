-- =====================================================================
--  Lists: permissions and genres
--
--  Permissions are ROWS. A new feature in the app = one INSERT, never
--  ALTER TABLE. The list also draws the checkboxes in user management
--  and validates what may be stored in users.us_acl.
-- =====================================================================

SET NAMES utf8mb4;

INSERT INTO acls (ac_key, ac_name, ac_description, ac_sort) VALUES
 ('rent_books',      'Rent and return',      'May record a rental and a return. Without it the buttons are drawn read-only.', 10),
 ('see_all_rentals', 'See others'' rentals', 'Without this right a user sees only their own. The backend filters by their id, not the client.', 20),
 ('see_statistics',  'Statistics',           'Overviews of the whole library.', 30),
 ('manage_books',    'Manage books',         'Create, change and retire books and genres.', 40),
 ('manage_users',    'Manage users',         'Create accounts and assign permissions. This is the admin.', 50),
 ('use_agent',       'Chat with the agent',  'May ask the agent. Every question costs model work.', 60);

INSERT INTO genres (ge_id, ge_name, ge_description) VALUES
 (1, 'Classic fiction',       'Novels and novellas that outlived their time.'),
 (2, 'Poetry',                'Verse, collections, poetic works.'),
 (3, 'Drama',                 'Plays written for the stage.'),
 (4, 'Adventure',             'Journeys, expeditions and suspense.'),
 (5, 'Detective',             'Crime and its unravelling.'),
 (6, 'Speculative fiction',   'Science fiction and utopias.'),
 (7, 'Philosophy and essays', 'Thinking about the world, not telling stories about it.'),
 (8, 'Myths and fairy tales', 'Stories older than the printing press.'),
 (9, 'History',               'Times that have been.');

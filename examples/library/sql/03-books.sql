-- =====================================================================
--  Books — sample data
--
--  PUBLIC DOMAIN ONLY: authors who died more than seventy years ago.
--  So this list can be shown, forked and printed without anyone dealing
--  with rights. The descriptions are written for this example, they are
--  not copied blurbs. Several Czech classics are included — Waggle was
--  developed in the Czech Republic.
--
--  When you replace the table with your own domain, this is the file
--  that goes first.
-- =====================================================================

SET NAMES utf8mb4;

INSERT INTO books (bo_name, bo_author, bo_genre, bo_year, bo_count, bo_price, bo_description) VALUES
 ('The Grandmother','Božena Němcová',1,1855,4,180.00,'A memory of a country childhood that became a national reader.'),
 ('Tales of the Little Quarter','Jan Neruda',1,1878,3,220.00,'Thirteen sketches of old Prague, each about one neighbour.'),
 ('A Bouquet of Folk Legends','Karel Jaromír Erben',2,1853,5,150.00,'Ballads in which every guilt is followed by retribution.'),
 ('May','Karel Hynek Mácha',2,1836,4,120.00,'A lyrical epic poem about guilt, punishment and futility.'),
 ('The Good Soldier Švejk','Jaroslav Hašek',1,1923,5,390.00,'War seen from below, where the greatest weapon is stupidity in the right place.'),
 ('R.U.R.','Karel Čapek',3,1920,3,160.00,'The play in which the word robot first appeared.'),
 ('War with the Newts','Karel Čapek',6,1936,4,290.00,'A satire about how a civilisation sells itself for profit.'),
 ('Krakatit','Karel Čapek',6,1924,2,260.00,'A man who invented an explosive and could not keep it.'),
 ('The White Disease','Karel Čapek',3,1937,2,150.00,'A doctor with a cure and a dictator who needs it.'),
 ('Darkness','Alois Jirásek',9,1915,2,310.00,'The years after White Mountain as a dusk in which one can still live.'),
 ('Old Czech Legends','Alois Jirásek',8,1894,3,240.00,'Forefather Čech, Bivoj, Libuše and others who were here before us.'),
 ('The Labyrinth of the World and the Paradise of the Heart','John Amos Comenius',7,1631,2,280.00,'A pilgrim walks through the world and finds only bustle in it.'),
 ('Romance for Flugelhorn','Josef Hora',2,1932,2,140.00,'Verses about love, death and one country summer.'),
 ('Fairy Tales','Karel Jaromír Erben',8,1865,3,170.00,'Tales collected before the city managed to forget them.'),
 ('Songs of a Slave','Svatopluk Čech',2,1894,2,130.00,'A collection that dared to speak of freedom at the end of the century.'),
 ('Nikola Šuhaj, Robber','Ivan Olbracht',1,1933,3,250.00,'A ballad from Subcarpathian Ruthenia about a man bullets could not touch.'),
 ('Capricious Summer','Vladislav Vančura',1,1926,3,190.00,'Three men, one tightrope act and a language nobody speaks.'),
 ('The Pied Piper','Viktor Dyk',1,1915,2,150.00,'Whoever plays with revenge leads a whole town away behind him.'),
 ('Crime and Punishment','Fyodor Dostoevsky',1,1866,4,420.00,'A student kills a pawnbroker and the rest of the book lives with it.'),
 ('The Brothers Karamazov','Fyodor Dostoevsky',1,1880,2,450.00,'Patricide as a pretext for asking whether anything is sacred.'),
 ('Anna Karenina','Leo Tolstoy',1,1878,3,430.00,'Passion against a society that always wins.'),
 ('War and Peace','Leo Tolstoy',9,1869,2,490.00,'The Napoleonic wars seen through five families.'),
 ('The Government Inspector','Nikolai Gogol',3,1836,2,140.00,'A nobody arrives in town and everyone bows before him.'),
 ('The Cherry Orchard','Anton Chekhov',3,1904,2,160.00,'The estate is sold and nobody lifts a hand to stop it.'),
 ('Twenty Thousand Leagues Under the Sea','Jules Verne',4,1870,4,330.00,'The Nautilus, Captain Nemo and the ocean as a whole world.'),
 ('Around the World in Eighty Days','Jules Verne',4,1873,4,300.00,'A wager, a timetable and one very punctual gentleman.'),
 ('The Mysterious Island','Jules Verne',4,1875,3,340.00,'Five castaways who build a civilisation from stone up.'),
 ('The Three Musketeers','Alexandre Dumas',4,1844,4,360.00,'Friendship, intrigue and swordplay in which more is always at stake.'),
 ('The Count of Monte Cristo','Alexandre Dumas',4,1845,2,470.00,'A wrongly imprisoned man returns as patient revenge.'),
 ('Oliver Twist','Charles Dickens',1,1838,3,320.00,'An orphan in London who refuses to become what is expected of him.'),
 ('A Christmas Carol','Charles Dickens',1,1843,5,160.00,'Three ghosts in one night and a miser for whom that is enough.'),
 ('Pride and Prejudice','Jane Austen',1,1813,4,290.00,'Two errors of judgement that take a whole novel to correct.'),
 ('Jane Eyre','Charlotte Brontë',1,1847,3,330.00,'A governess who will not be told and a house with a secret.'),
 ('Wuthering Heights','Emily Brontë',1,1847,2,320.00,'A love so obsessive that it outlives both who had it.'),
 ('The Adventures of Sherlock Holmes','Arthur Conan Doyle',5,1892,5,280.00,'Twelve cases and a method everyone has copied since.'),
 ('The Hound of the Baskervilles','Arthur Conan Doyle',5,1902,4,260.00,'A family curse, a moor and a dog that glows.'),
 ('The Murders in the Rue Morgue','Edgar Allan Poe',5,1841,3,180.00,'The first detective story in history, and with a locked room at once.'),
 ('The Raven and Other Poems','Edgar Allan Poe',2,1845,3,170.00,'Verses that sound like footsteps behind the door.'),
 ('The Picture of Dorian Gray','Oscar Wilde',1,1890,3,270.00,'The portrait ages instead of its owner, and the bill comes anyway.'),
 ('The Importance of Being Earnest','Oscar Wilde',3,1895,2,150.00,'A comedy where the only serious problem is a name.'),
 ('Hamlet','William Shakespeare',3,1603,4,200.00,'A prince who knows what he must do and puts it off for the whole play.'),
 ('Romeo and Juliet','William Shakespeare',3,1597,4,190.00,'Two families, one hurry and everything badly timed.'),
 ('The Odyssey','Homer',8,1,3,380.00,'Ten years of the journey home, long after the war has ended.'),
 ('The Iliad','Homer',8,1,2,380.00,'The ninth year of the siege of Troy and one very angry hero.'),
 ('Don Quixote','Miguel de Cervantes',1,1605,2,460.00,'Whoever reads too many romances starts fighting windmills.'),
 ('Les Misérables','Victor Hugo',1,1862,2,480.00,'A stolen loaf of bread and the nineteen years someone pays for it.'),
 ('Madame Bovary','Gustave Flaubert',1,1856,2,310.00,'Country life against what the books promised.'),
 ('Moby-Dick','Herman Melville',4,1851,2,410.00,'Captain Ahab and an obsession that sinks the whole crew.'),
 ('The Adventures of Tom Sawyer','Mark Twain',4,1876,4,250.00,'A boy, a fence to paint and a funeral he attends himself.'),
 ('Treasure Island','Robert Louis Stevenson',4,1883,4,270.00,'A map with an X and a pirate you cannot trust with even one leg.'),
 ('The Time Machine','Herbert George Wells',6,1895,3,210.00,'A journey to the year 802,701, where mankind has divided its roles.'),
 ('The War of the Worlds','Herbert George Wells',6,1898,3,240.00,'Martians have landed in England and nobody was curious about them.'),
 ('The Trial','Franz Kafka',1,1925,3,280.00,'Josef K. is accused and nobody tells him of what.'),
 ('The Metamorphosis','Franz Kafka',1,1915,4,140.00,'He wakes up as an insect and the family treats it as a nuisance.'),
 ('Faust','Johann Wolfgang von Goethe',3,1808,2,350.00,'A wager for a soul, made by a scholar out of sheer boredom.'),
 ('Thus Spoke Zarathustra','Friedrich Nietzsche',7,1883,2,300.00,'Philosophy written as prophecy, with all the risks of that form.'),
 ('Meditations','Marcus Aurelius',7,180,3,230.00,'An emperor''s notes to himself, not to us. That is why they work.'),
 ('The Republic','Plato',7,1,2,340.00,'A dialogue on justice that ends in a design for a state.'),
 ('Fairy Tales','Hans Christian Andersen',8,1837,5,220.00,'The ugly duckling, the tin soldier and the emperor without clothes.'),
 ('Grimms'' Fairy Tales','Jacob and Wilhelm Grimm',8,1812,5,240.00,'Versions much darker than today''s.');

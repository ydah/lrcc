.bail on
CREATE TABLE items(id INTEGER PRIMARY KEY, name TEXT UNIQUE, price INTEGER);
INSERT INTO items VALUES (1,'pear',12),(2,'apple',30);
BEGIN;
DELETE FROM items;
ROLLBACK;
SELECT count(*), sum(price) FROM items;
SELECT name FROM items ORDER BY name;
WITH RECURSIVE seq(n) AS (VALUES(1) UNION ALL SELECT n+1 FROM seq WHERE n<10)
SELECT sum(n) FROM seq;
PRAGMA integrity_check;

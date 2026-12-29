	/* ---- "Fetch for all my games" (cfgsrc_screen_test.c, in main). Site: SLUS_212.43 and .01 have one, .02 a web page, the rest 404 */
#define ALL { D, "", NULL }, { X, ">Fetch for all my games", NULL }
	for (i = 3; i < 7; i++) { snprintf(g[i].id, sizeof g[i].id, "SLUS_000.%02d", i - 2); snprintf(g[i].shown, sizeof g[i].shown, "Game%d", i - 2); g[i].where = 3; }
	strcpy(g[7].id, "SLUS_212.43"); strcpy(g[7].shown, "MGS3 again"); g[7].where = 3; n_games[P_PS2] = 8;
	banswer = CONF; blen = 12; date = 1700000000; site = site_mixed; asked = 0; order[0] = 0; judged = 0; remove(CP_LOG);
	run("all: the site and how many; Circle asks nothing", (step[]){ ALL, { O, "Ask this site for each game?|example.com|X: fetch  " DOT "  Circle: back|>Not fetched yet=5 games|", "All again" }, { O, ">Fetch for all my games", NULL }, {0} });
	ok("nothing went out", !asked);
	run("all: the result", (step[]){ ALL, { X, "Not fetched yet=5 games", NULL }, { O, "Done.|Circle: back|>Saved=2|Not on the site=2|Failed=1|No known serial=1|", "Had one" }, { O, "|MGS3=Fetched|No serial=None|Game1=Fetched|Game2=None|Game3=None|Game4=None|MGS3 again=Fetched|", NULL }, {0} });
	ok("each serial once, in the list's order", asked == 5 && !strcmp(order, "SLUS_212.43 SLUS_000.01 SLUS_000.02 SLUS_000.03 SLUS_000.04 ") && judged == 1700000000);
	ok("a line for each", rdf(CP_LOG, b, sizeof b) > 0 && strstr(b, "fetch SLUS_212.43.CONFIG from example.com: 200, 12 bytes, a config\n") && strstr(b, "fetch SLUS_000.02.CONFIG from example.com: 200, 28 bytes, refused\n") && strstr(b, "fetch SLUS_000.04.CONFIG from example.com: 404, 0 bytes, nothing kept\n") && !strstr(b, "SECRET"));
	asked = 0; order[0] = 0;
	run("all, a second time: only those without, and it says so", (step[]){ ALL, { X, ">Not fetched yet=3 games|All again=5 games|", NULL }, { O, "Saved=0|Not on the site=2|Failed=1|Had one already=2|", NULL }, { O, "", NULL }, {0} });
	ok("the two there were not asked", asked == 3 && !strstr(order, "SLUS_212.43") && !strstr(order, "SLUS_000.01"));
	asked = 0;
	run("all again when the player says so", (step[]){ ALL, { D, ">Not fetched yet", NULL }, { X, ">All again=5 games", NULL }, { O, "Saved=2|Not on the site=2|Failed=1|", "Had one" }, { O, "", NULL }, {0} });
	ok("all five", asked == 5);
	site = NULL; st_answer = -3; asked = 0;
	run("a dead site: three tries, why, and what was not asked", (step[]){ ALL, { D, "", NULL }, { X, ">All again", NULL }, { O, "Prism only uses https.", NULL }, { O, "Stopped: three failures in a row.|Circle: back|>Saved=0|Not on the site=0|Failed=3|No known serial=1|Not asked=2|", NULL }, { O, "MGS3=Fetched", NULL }, {0} });
	ok("three requests; the old files stay", asked == 3 && rdf(GOT, b, sizeof b) == 12 && !memcmp(b, CONF, 12));
	st_answer = -7; asked = 0;
	run("three slow answers: stop, and no word of a certificate", (step[]){ ALL, { D, "", NULL }, { X, "", NULL }, { O, "The site did not answer in time.", "certificate" }, { O, "Stopped: three failures in a row.|Circle: back|>Saved=0|Not on the site=0|Failed=3|", NULL }, { O, "", NULL }, {0} });
	ok("three", asked == 3);
	st_answer = 429; asked = 0;
	run("a site that says no: stop asking", (step[]){ ALL, { D, "", NULL }, { X, "", NULL }, { O, "The site answered 429", NULL }, { O, "Failed=3|", NULL }, { O, "", NULL }, {0} });
	ok("three", asked == 3);
	site = site_gaps; asked = 0;
	run("failures apart from each other do not stop it", (step[]){ ALL, { D, "", NULL }, { X, "", NULL }, { O, "Done.|Circle: back|>Saved=1|Not on the site=0|Failed=4|", NULL }, { O, "", NULL }, {0} });
	ok("all five asked", asked == 5);
	site = site_pages; asked = 0;
	run("a web page for every unknown game does not stop it", (step[]){ ALL, { D, "", NULL }, { X, "", NULL }, { O, "Done.|Circle: back|>Saved=0|Not on the site=0|Failed=5|", NULL }, { O, "", NULL }, {0} });
	ok("all five asked", asked == 5);
	site = site_mixed; asked = 0; stop_at = 2;
	run("Circle stops it between two games", (step[]){ ALL, { D, "", NULL }, { X, "", NULL }, { O, "Stopped by you.|Circle: back|>Saved=2|Not on the site=0|Failed=0|No known serial=1|Not asked=3|", NULL }, { O, "", NULL }, {0} });
	ok("two asked", asked == 2); banswer = CONF; blen = 12;
	ok("no request has more than 40 s", lim_max == 40); lim_max = 0; asked = 0; slow = 30;
	run("a slow site: the whole pass has an end", (step[]){ ALL, { D, "", NULL }, { X, "", NULL }, { O, "Stopped: the site is too slow.|Circle: back|>Saved=2|", NULL }, { O, "", NULL }, {0} });
	ok("3 requests in 75 s, 20 s at most for each", asked == 3 && lim_max == 20); slow = 0;
	on = 0; run("the setting is off: said after", (step[]){ ALL, { D, "", NULL }, { X, "", NULL }, { O, "Saved=2", NULL }, { O, "PS2 game configs is off: turn it on to use them.", NULL }, { O, "", NULL }, {0} }); on = 1;
	{ int k = n_games[P_PS2]; char keepid[12]; n_games[P_PS2] = 2; strcpy(keepid, g[0].id); g[0].id[0] = 0; asked = 0; run("no game with a serial", (step[]){ ALL, { O, "No game in this list has a known serial", NULL }, { O, "", NULL }, {0} }); ok("not asked", !asked); strcpy(g[0].id, keepid); n_games[P_PS2] = k; }
	gone_net = 1; run("no network: said, nothing asked", (step[]){ ALL, { D, "", NULL }, { X, "", NULL }, { O, "not connected", NULL }, { O, "", NULL }, {0} }); gone_net = 0; ok("not asked", !asked);
	ok("the limit is off after it", !lim); site = NULL; st_answer = 200; n_games[P_PS2] = 3;

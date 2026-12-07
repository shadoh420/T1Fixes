// HudKit test (working copy only).  Tribes.exe -host Raindance +exec hudkit_test.cs
// The test writes "HUDTEST hk ..." lines to console.log. It takes no screenshots.

exec("hudtest.cs");

function HudTest::hk(%what, %value, %expect) {
	%result = "FAIL";
	if (%value == %expect)
		%result = "ok";
	echo("HUDTEST hk " @ %result @ " " @ %what @ " = \"" @ %value @ "\" (expect \"" @ %expect @ "\")");
}

function HudTest::hkTests() {
	HudTest::hk("version", HudKit::getVersion(), "0.1");
	HudTest::hk("loose png", Image::getSize("Modules/SkiJet/SkiJetSky.png"), "224 96");
	HudTest::hk("png in zip", Image::getSize("HH_Icon_Red.png"), "24 27");
	HudTest::hk("bmp name, png file", Image::getSize("HH_Icon_Red.bmp"), "24 27");
	HudTest::hk("missing", Image::getSize("NoSuchImage.png"), "");
	HudTest::hk("not an image", Image::getSize("Modules/SkiJet/SkiJet.acs.cs"), "");
	HudTest::hk("again (cached)", Image::getSize("Modules/SkiJet/SkiJetSky.png"), "224 96");
	$HudTest::ms0 = Time::getMs();
	$HudTest::sim0 = getSimTime();
	HudTest::hk("elapsed first call", Time::elapsed(hktest), "0.000000");
	schedule("HudTest::hkLater();", 2);
}

// Later: the two HudKit clocks must agree (within 2 ms) and show time passed.
// Do not compare them with schedule(): schedule counts game time, and game
// time can run ahead of real time just after you connect (seen: 0.24 s real
// time for a 2 s schedule). The game-time delta is in the log for reference.
function HudTest::hkLater() {
	%e = Time::elapsed(hktest);
	%ms = Time::getMs() - $HudTest::ms0;
	echo("HUDTEST hk elapsed=" @ %e @ " getMs delta=" @ %ms @ " game time delta=" @ (getSimTime() - $HudTest::sim0));
	HudTest::hk("clocks agree", abs(%e * 1000 - %ms) <= 2, 1);
	HudTest::hk("time passed", %e > 0.05, 1);
}

function HudTest::onConnected() {
	echo("HUDTEST connected");
	schedule("HudTest::hkTests();", 3);
	schedule("echo(\"HUDTEST quit\"); quit();", 7);
}

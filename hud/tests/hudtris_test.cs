// HUDtris test (working copy only): hudtest.cs plus HUDtris steps.
//   Tribes.exe -host Raindance +exec hudtris_test.cs        (the 1.40 port)
//   Tribes.exe -host Raindance +exec hudtris_orig_test.cs   (the 1.11 original)
// Shot 1: HUDtris shown, intro overlay. Shot 2: about 8 s into a game.

exec("hudtest.cs");
if ($HudTest::Original)
	exec("cowboy\\HUDtris.cs");

function HudTest::onConnected() {
	echo("HUDTEST connected");
	schedule("focusServer(); HudTest::spawn(); focusClient();", 3);
	// port toggle, then the 1.11 Presto toggle; whichever is undefined just errors
	schedule("echo(\"HUDTEST toggle\"); HUDtris::Toggle(); HUD::ToggleDisplay(HUDtris);", 5);
	schedule("HudTest::shot();", 8);
	schedule("echo(\"HUDTEST start\"); HUDtris::KeyPress(1, left);", 9);
	schedule("HUDtris::KeyPress(0, left);", 9.1);
	schedule("HudTest::shot();", 17);
	schedule("echo(\"HUDTEST quit\"); quit();", 20);
}

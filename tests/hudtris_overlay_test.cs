// HUDtris overlay test (working copy only): intro, every game-over text, the high-score text.
//   Tribes.exe -host Raindance +exec hudtris_overlay_test.cs
// Shots: sshot0000 intro, 0001-0008 SetOverlayText(0..7), 0009 high score.

exec("hudtest.cs");

function HudTest::overlay(%i) {
	echo("HUDTEST overlay " @ %i);
	$HUDtris::CurrentScore = 2450;
	$HUDtris::Level = 10;
	$pref::HUDtris::HighScore = 2450;
	if (%i == 8)
		HUDtris::BoardOverlayNewHighScore();
	else
		Control::SetValue(Object::getName($HUDtris::BoardOverlayText), HUDtris::SetOverlayText(%i));
}

function HudTest::onConnected() {
	echo("HUDTEST connected");
	schedule("focusServer(); HudTest::spawn(); focusClient();", 3);
	schedule("echo(\"HUDTEST toggle\"); HUDtris::Toggle();", 5);
	schedule("HudTest::shot();", 8);
	for (%i = 0; %i < 9; %i++) {
		schedule("HudTest::overlay(" @ %i @ ");", 9 + %i);
		schedule("HudTest::shot();", 9.5 + %i);
	}
	schedule("echo(\"HUDTEST quit\"); quit();", 20);
}

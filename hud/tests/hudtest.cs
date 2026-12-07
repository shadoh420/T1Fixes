// HUD test harness (working copy only). Run with:
//   Tribes.exe -host Raindance +exec hudtest.cs
// Windowed, spawns the local player, screenshots the HUD, quits.

$console::logmode = 2;
$pref::VideoFullScreen = "FALSE";
echo("HUDTEST loaded");

function HudTest::spawn() {
	echo("HUDTEST spawn");
	for (%cl = Client::getFirst(); %cl != -1; %cl = Client::getNext(%cl)) {
		%cl.observerMode = "";
		Game::playerSpawn(%cl, false);
	}
}

function HudTest::shot() {
	echo("HUDTEST shot");
	screenShot(MainWindow);
	echo("HUDTEST shot done");
}

function HudTest::onConnected() {
	echo("HUDTEST connected");
	schedule("focusServer(); HudTest::spawn(); focusClient();", 3);
	schedule("HudTest::shot();", 10);
	schedule("echo(\"HUDTEST quit\"); quit();", 13);
}

Event::Attach(eventConnected, HudTest::onConnected);

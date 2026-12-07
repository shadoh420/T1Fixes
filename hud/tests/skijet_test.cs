// SkiJet test (working copy only).  Tribes.exe -host Raindance +exec skijet_test.cs
// Shots: 0000 intro, 0001-0003 autopilot run, 0004 game over.
// Logs every jet press (HUDTEST keyjet) and each control's position/extent (HUDTEST ctl).

exec("hudtest.cs");

// test autopilot: press/release jet through SkiJet::KeyJet (the path the key map calls)
// when a mine or turret is close ahead and we are not yet high enough; never for discs
function HudTest::pilot() {
	if (!$HudTest::Pilot)
		return;
	%need = false;
	for (%i = 0; %i < $SkiJet::Slots; %i++) {
		%t = $SkiJet::T[%i];
		if ($SkiJet::On[%i] && %t != 2 && $SkiJet::X[%i] > $SkiJet::PX - 12
				&& $SkiJet::X[%i] < $SkiJet::PX + 12 + $SkiJet::Speed * 0.4
				&& $SkiJet::Y > $SkiJet::TY[%t] - 22)
			%need = true;
	}
	if (%need != $SkiJet::Jet)
		SkiJet::KeyJet(%need);
	schedule("HudTest::pilot();", 0.015);
}

function HudTest::state(%tag) {
	echo("HUDTEST " @ %tag @ " state=" @ $SkiJet::State @ " dist=" @ floor($SkiJet::Dist) @ " speed=" @ floor($SkiJet::Speed) @ " y=" @ floor($SkiJet::Y) @ " energy=" @ $SkiJet::Energy @ " frame=" @ $SkiJet::Frame @ " dt=" @ $SkiJet::DT @ " hi=" @ $pref::SkiJet::HighScore @ " t=" @ getSimTime());
}

function HudTest::dump() {
	%n = String::explode("Sky RidgeA RidgeB GroundA GroundB Obs0 Player Energy Score Text", " ", "hudtestctl");
	for (%i = 0; %i < %n; %i++) {
		%c = "SkiJet::" @ $hudtestctl[%i];
		echo("HUDTEST ctl " @ %c @ " id=" @ nameToID(%c) @ " pos=" @ Control::getPosition(%c) @ " ext=" @ Control::getExtent(%c) @ " vis=" @ Control::getVisible(%c) @ " val=" @ Control::getValue(%c));
	}
	echo("HUDTEST hud pos=" @ Control::getPosition("SkiJet::Hud") @ " ext=" @ Control::getExtent("SkiJet::Hud"));
}

// same as the module's, plus a log line: who presses jet, and when
function SkiJet::KeyJet(%down) {
	echo("HUDTEST keyjet " @ %down @ " pilot=" @ $HudTest::Pilot @ " state=" @ $SkiJet::State @ " t=" @ getSimTime());
	$SkiJet::Jet = %down;
	if (%down && $SkiJet::State != play && getSimTime() >= $SkiJet::RestartAt) {
		SkiJet::Start();
		return;
	}
	if (%down && $SkiJet::State == play && $SkiJet::OnGround && $SkiJet::Energy > 0)
		$SkiJet::VY = -$SkiJet::Hop;
}

function HudTest::onConnected() {
	echo("HUDTEST connected");
	schedule("focusServer(); HudTest::spawn(); focusClient();", 3);
	schedule("echo(\"HUDTEST toggle\"); SkiJet::Toggle(); HudTest::dump();", 5);
	schedule("HudTest::state(intro); HudTest::shot();", 7);
	schedule("SkiJet::KeyJet(1); SkiJet::KeyJet(0); $HudTest::Pilot = true; HudTest::pilot();", 8);
	schedule("HudTest::state(run1); HudTest::dump(); HudTest::shot();", 11);
	schedule("HudTest::state(run2); HudTest::shot();", 14);
	schedule("HudTest::state(run3); HudTest::shot();", 17);
	schedule("$HudTest::Pilot = false; SkiJet::KeyJet(0);", 17.5);
	schedule("HudTest::state(over); HudTest::shot();", 23);
	schedule("HudTest::dump(); echo(\"HUDTEST quit\"); quit();", 25);
}

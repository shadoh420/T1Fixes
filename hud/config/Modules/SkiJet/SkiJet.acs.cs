// SkiJet: an endless runner HUD for Tribes 1.40 (original game and art).
// Ski along at rising speed. Hold the jet key to fly; energy drains in the air and refills on
// the ground. Jet over mines and turrets; dodge incoming discs, which fly at any height.
//
//   Toggle: alt j      Jet: space (only while SkiJet is showing; it hides your ski key)
//
// Pure script + PNGs: Hud::New / Hud::Add (Core\Hud.cs), FearGuiFormattedText "<B x,y:file>"
// bitmaps, Control::setPosition / setExtent (SimGui console commands, retail 0054aac0).
// Children are clipped to the HUD's rect (stock Control::renderChildControls).

$SkiJet::KeyToggleMod = "alt";
$SkiJet::KeyToggle = "j";
$SkiJet::KeyJet = "space";
$SkiJet::DefaultFracPos = "0.5 0.18 0";

$SkiJet::Art = "Modules/SkiJet/SkiJet";
$SkiJet::W = 224;
$SkiJet::H = 96;
$SkiJet::Ground = 78;           // ground surface y
$SkiJet::PX = 28;               // player x
$SkiJet::PH = 16;               // player height to the skis
$SkiJet::Top = 14;              // highest the player can fly (below the score)
$SkiJet::Gravity = 560;         // px/s^2
$SkiJet::Thrust = 980;          // while held
$SkiJet::Hop = 130;             // instant lift when you press on the ground
$SkiJet::Rise = 170;            // max climb speed, px/s
$SkiJet::Fall = 280;            // max fall speed
$SkiJet::Drain = 1.0;           // energy/s while jetting (energy is 0..1)
$SkiJet::Regen = 0.7;           // energy/s on the ground
$SkiJet::Speed0 = 80;           // px/s
$SkiJet::SpeedMax = 200;
$SkiJet::Accel = 3;             // px/s per second
$SkiJet::Tick = 0.015;          // under one frame: the loop runs about once per frame
$SkiJet::Slots = 4;

// obstacle types: art, width, height, top y, extra speed, hit box (x0 y0 x1 y1 inside the sprite)
$SkiJet::Type[0] = "Mine";   $SkiJet::TW[0] = 10; $SkiJet::TH[0] = 5;  $SkiJet::TY[0] = 73; $SkiJet::TV[0] = 0;  $SkiJet::Box[0] = "1 1 9 5";
$SkiJet::Type[1] = "Turret"; $SkiJet::TW[1] = 12; $SkiJet::TH[1] = 16; $SkiJet::TY[1] = 62; $SkiJet::TV[1] = 0;  $SkiJet::Box[1] = "0 1 8 16";
$SkiJet::Type[2] = "Disc";   $SkiJet::TW[2] = 16; $SkiJet::TH[2] = 5;  $SkiJet::TY[2] = 50; $SkiJet::TV[2] = 70; $SkiJet::Box[2] = "10 0 16 5";

function SkiJet::Bitmap(%name) {
	return "<B0,0:" @ $SkiJet::Art @ %name @ ".png>";
}

function SkiJet::Add(%name, %x, %y, %w, %h, %art) {
	newObject(%name, FearGuiFormattedText, %x, %y, %w, %h);
	Hud::Add("SkiJet::Hud", %name);
	if (%art != "")
		Control::setValue(%name, SkiJet::Bitmap(%art));
}

function SkiJet::MakeHUD() {
	if ($SkiJet::Loaded)
		return;
	$SkiJet::Loaded = true;
	Hud::New("SkiJet::Hud", 0, 0, $SkiJet::W, $SkiJet::H, SkiJet::Wake, SkiJet::Sleep);
	if ($pref::hudPositions["SkiJet::Hud"] == "")
		$Hud::Huds["SkiJet::Hud"].fracPos = $SkiJet::DefaultFracPos;
	Control::setVisible("SkiJet::Hud", false);

	// added in draw order
	SkiJet::Add("SkiJet::Sky", 0, 0, $SkiJet::W, $SkiJet::H, "Sky");
	// A formatted-text control is forced to its parent's width and drops a wider bitmap
	// ([rebuild] SimGuiTextFormat.cpp:887-888; confirmed in game), so scrolling layers are
	// two W-wide copies side by side, placed at -x and W-x.
	SkiJet::Add("SkiJet::RidgeA", 0, 38, $SkiJet::W, 40, "Ridge");
	SkiJet::Add("SkiJet::RidgeB", $SkiJet::W, 38, $SkiJet::W, 40, "Ridge");
	SkiJet::Add("SkiJet::GroundA", 0, $SkiJet::Ground, $SkiJet::W, $SkiJet::H - $SkiJet::Ground, "Ground");
	SkiJet::Add("SkiJet::GroundB", $SkiJet::W, $SkiJet::Ground, $SkiJet::W, $SkiJet::H - $SkiJet::Ground, "Ground");
	for (%i = 0; %i < $SkiJet::Slots; %i++) {
		SkiJet::Add("SkiJet::Obs" @ %i, 0, 0, 16, 16, "");
		Control::setVisible("SkiJet::Obs" @ %i, false);
	}
	SkiJet::Add("SkiJet::Player", $SkiJet::PX, $SkiJet::Ground - $SkiJet::PH, 14, 17, "Run1");
	SkiJet::Add("SkiJet::Energy", 4, 4, 40, 4, "Energy");
	SkiJet::Add("SkiJet::Score", 0, 0, $SkiJet::W - 4, 14, "");   // full width, <jr>: see above
	SkiJet::Add("SkiJet::Text", 0, 14, $SkiJet::W, 80, "");    // 5 lines of ~14 px

	SkiJet::Reset();
	SkiJet::Message("<jc><f2>SkiJet\n<f1>Hold " @ $SkiJet::KeyJet @ ": jet over\nmines and turrets,\ndodge the discs.\n<f2>" @ $SkiJet::KeyJet @ " to start");
}

function SkiJet::Message(%text) {
	Control::setValue("SkiJet::Text", %text);
	Control::setVisible("SkiJet::Text", %text != "");
}

function SkiJet::Reset() {
	$SkiJet::State = wait;
	$SkiJet::Y = $SkiJet::Ground - $SkiJet::PH;
	$SkiJet::VY = 0;
	$SkiJet::OnGround = true;
	$SkiJet::Energy = 1;
	$SkiJet::Speed = $SkiJet::Speed0;
	$SkiJet::Dist = 0;
	$SkiJet::NextGap = 120;
	$SkiJet::GroundX = 0;
	$SkiJet::RidgeX = 0;
	for (%i = 0; %i < $SkiJet::Slots; %i++) {
		$SkiJet::On[%i] = false;
		Control::setVisible("SkiJet::Obs" @ %i, false);
	}
	SkiJet::Draw(0);
}

function SkiJet::Start() {
	SkiJet::Reset();
	$SkiJet::State = play;
	SkiJet::ResetClock();
	SkiJet::Message("");
}

function SkiJet::Spawn() {
	for (%i = 0; %i < $SkiJet::Slots; %i++)
		if (!$SkiJet::On[%i])
			break;
	if (%i == $SkiJet::Slots)
		return;
	%r = getRandom();
	%t = 0;
	if (%r > 0.45) %t = 1;
	// discs only once you are moving, and never right after a turret (a disc at the height
	// you need to clear the turret would leave no way through)
	if (%r > 0.75 && $SkiJet::Speed > 100 && $SkiJet::LastType != 1) %t = 2;
	$SkiJet::LastType = %t;
	$SkiJet::On[%i] = true;
	$SkiJet::T[%i] = %t;
	$SkiJet::X[%i] = $SkiJet::W;
	// discs come in at any height: a quarter skim the snow (hop over), the rest fly at
	// 22-54 (a standing skier's head is at 63, so stay low or go over the top)
	%y = $SkiJet::TY[%t];
	if (%t == 2) {
		if (getRandom() < 0.25)
			%y = 66 + floor(getRandom() * 5);
		else
			%y = 22 + floor(getRandom() * 33);
	}
	$SkiJet::OY[%i] = %y;
	%c = "SkiJet::Obs" @ %i;
	Control::setValue(%c, SkiJet::Bitmap($SkiJet::Type[%t]));
	Control::setExtent(%c, $SkiJet::TW[%t], $SkiJet::TH[%t]);
	Control::setPosition(%c, $SkiJet::W, %y);
	Control::setVisible(%c, true);
	// next gap: about 0.8-1.7 s of travel, so there is always room to land and refuel a bit
	$SkiJet::NextGap = $SkiJet::Speed * (0.8 + getRandom() * 0.9) + 30;
}

// true if obstacle slot %i overlaps the player
function SkiJet::Hit(%i) {
	%t = $SkiJet::T[%i];
	String::explode($SkiJet::Box[%t], " ", "skijetbox");
	%ox = floor($SkiJet::X[%i]);
	%oy = $SkiJet::OY[%i];
	%px = $SkiJet::PX;
	%py = floor($SkiJet::Y);
	return (%ox + $skijetbox[0] < %px + 11) && (%ox + $skijetbox[2] > %px + 3)
		&& (%oy + $skijetbox[1] < %py + 16) && (%oy + $skijetbox[3] > %py + 1);
}

function SkiJet::Update() {
	// measured frame time, smoothed. ponytail: getSimTime prints "%g" (6 digits), so after
	// ~17 min of session time it steps in 0.01 s (0.1 s after ~3 h); the smoothing hides the
	// first, not the second. A plugin clock is the upgrade if long sessions stutter.
	%now = getSimTime();
	%dt = %now - $SkiJet::Last;
	$SkiJet::Last = %now;
	if (%dt > 0.1) %dt = 0.1;    // alt-tab or a hitch: don't teleport
	if (%dt < 0) %dt = 0;
	$SkiJet::DT = $SkiJet::DT * 0.7 + %dt * 0.3;
	%dt = $SkiJet::DT;

	%floor = $SkiJet::Ground - $SkiJet::PH;
	$SkiJet::Jetting = $SkiJet::Jet && $SkiJet::Energy > 0;
	$SkiJet::VY += $SkiJet::Gravity * %dt;
	if ($SkiJet::Jetting) {
		$SkiJet::VY -= $SkiJet::Thrust * %dt;
		$SkiJet::Energy -= $SkiJet::Drain * %dt;
		if ($SkiJet::Energy < 0) $SkiJet::Energy = 0;
	}
	if ($SkiJet::VY < -$SkiJet::Rise) $SkiJet::VY = -$SkiJet::Rise;
	if ($SkiJet::VY > $SkiJet::Fall) $SkiJet::VY = $SkiJet::Fall;
	$SkiJet::Y += $SkiJet::VY * %dt;
	if ($SkiJet::Y < $SkiJet::Top) { $SkiJet::Y = $SkiJet::Top; $SkiJet::VY = 0; }
	$SkiJet::OnGround = $SkiJet::Y >= %floor;
	if ($SkiJet::OnGround) {
		$SkiJet::Y = %floor;
		$SkiJet::VY = 0;
		if (!$SkiJet::Jetting) {
			$SkiJet::Energy += $SkiJet::Regen * %dt;
			if ($SkiJet::Energy > 1) $SkiJet::Energy = 1;
		}
	}

	$SkiJet::Speed += $SkiJet::Accel * %dt;
	if ($SkiJet::Speed > $SkiJet::SpeedMax) $SkiJet::Speed = $SkiJet::SpeedMax;
	%move = $SkiJet::Speed * %dt;
	$SkiJet::Dist += %move;
	$SkiJet::NextGap -= %move;
	if ($SkiJet::NextGap <= 0)
		SkiJet::Spawn();

	for (%i = 0; %i < $SkiJet::Slots; %i++) {
		if (!$SkiJet::On[%i])
			continue;
		%t = $SkiJet::T[%i];
		$SkiJet::X[%i] -= %move + $SkiJet::TV[%t] * %dt;
		if ($SkiJet::X[%i] < -$SkiJet::TW[%t]) {
			$SkiJet::On[%i] = false;
			Control::setVisible("SkiJet::Obs" @ %i, false);
			continue;
		}
		Control::setPosition("SkiJet::Obs" @ %i, floor($SkiJet::X[%i]), $SkiJet::OY[%i]);
		if (SkiJet::Hit(%i)) {
			SkiJet::Crash();
			return;
		}
	}
	SkiJet::Draw(%dt);
}

function SkiJet::Draw(%dt) {
	// wrap by subtraction: % works on integers and would drop the sub-pixel part
	$SkiJet::GroundX += $SkiJet::Speed * %dt;
	if ($SkiJet::GroundX >= 16) $SkiJet::GroundX -= 16;
	$SkiJet::RidgeX += $SkiJet::Speed * 0.25 * %dt;
	if ($SkiJet::RidgeX >= $SkiJet::W) $SkiJet::RidgeX -= $SkiJet::W;
	%g = floor($SkiJet::GroundX);
	%r = floor($SkiJet::RidgeX);
	Control::setPosition("SkiJet::GroundA", -%g, $SkiJet::Ground);
	Control::setPosition("SkiJet::GroundB", $SkiJet::W - %g, $SkiJet::Ground);
	Control::setPosition("SkiJet::RidgeA", -%r, 38);
	Control::setPosition("SkiJet::RidgeB", $SkiJet::W - %r, 38);
	Control::setPosition("SkiJet::Player", $SkiJet::PX, floor($SkiJet::Y));

	if ($SkiJet::Jetting)
		%frame = "Jet";
	else if (!$SkiJet::OnGround)
		%frame = "Run2";
	else if (floor($SkiJet::Dist / 14) % 2)
		%frame = "Run2";
	else
		%frame = "Run1";
	if (%frame != $SkiJet::Frame) {
		$SkiJet::Frame = %frame;
		Control::setValue("SkiJet::Player", SkiJet::Bitmap(%frame));
	}

	%e = floor($SkiJet::Energy * 40);
	if (%e != $SkiJet::EnergyW) {
		$SkiJet::EnergyW = %e;
		Control::setVisible("SkiJet::Energy", %e > 0);
		Control::setExtent("SkiJet::Energy", %e, 4);
	}

	%score = floor($SkiJet::Dist / 10);
	if (%score != $SkiJet::ShownScore || %dt == 0) {
		$SkiJet::ShownScore = %score;
		// one font only: a <f> switch mid-line under <jr> drew both parts on top of each other
		Control::setValue("SkiJet::Score", "<jr><f1>" @ %score @ "   HI " @ $pref::SkiJet::HighScore);
	}
}

function SkiJet::Crash() {
	$SkiJet::State = over;
	$SkiJet::Jetting = false;
	$SkiJet::RestartAt = getSimTime() + 1;
	%score = floor($SkiJet::Dist / 10);
	%best = "";
	if (%score > $pref::SkiJet::HighScore) {
		$pref::SkiJet::HighScore = %score;
		%best = "\n<f2>New high score!";
	}
	SkiJet::Draw(0);
	SkiJet::Message("<jc><f2>Wiped out!\n<f1>" @ %score @ " metres" @ %best @ "\n\n<f1>" @ $SkiJet::KeyJet @ " to go again");
}

function SkiJet::ResetClock() {
	$SkiJet::Last = getSimTime();
	$SkiJet::DT = 0.016;
}

function SkiJet::KeyJet(%down) {
	$SkiJet::Jet = %down;
	if (%down && $SkiJet::State != play && getSimTime() >= $SkiJet::RestartAt) {
		SkiJet::Start();
		return;
	}
	// a press on the ground lifts at once; holding keeps jetting
	if (%down && $SkiJet::State == play && $SkiJet::OnGround && $SkiJet::Energy > 0)
		$SkiJet::VY = -$SkiJet::Hop;
}

// update loop, alive while the HUD is showing
function SkiJet::Loop() {
	if (!$SkiJet::Awake || !Control::getVisible("SkiJet::Hud"))
		return;
	if ($SkiJet::State == play)
		SkiJet::Update();
	Schedule::Add("SkiJet::Loop();", $SkiJet::Tick);
}

function SkiJet::Wake() {
	$SkiJet::Awake = true;
	if (Control::getVisible("SkiJet::Hud"))
		SkiJet::KeysOn();
	SkiJet::ResetClock();
	SkiJet::Loop();
}

function SkiJet::Sleep() {
	Schedule::Cancel("SkiJet::Loop();");
	$SkiJet::Awake = false;
	SkiJet::KeysOff();
}

function SkiJet::KeysOn() {
	if (!$SkiJet::KeysPushed) {
		pushActionMap("skijet.sae");
		$SkiJet::KeysPushed = true;
	}
}

function SkiJet::KeysOff() {
	$SkiJet::Jet = false;
	if ($SkiJet::KeysPushed) {
		popActionMap("skijet.sae");
		$SkiJet::KeysPushed = false;
	}
}

function SkiJet::Toggle() {
	%show = !Control::getVisible("SkiJet::Hud");
	Control::setVisible("SkiJet::Hud", %show);
	if (%show) {
		SkiJet::KeysOn();
		SkiJet::ResetClock();
		SkiJet::Loop();
	}
	else
		SkiJet::KeysOff();
}

// own maps: newActionMap on an existing map clears it, so never playMap.sae
function SkiJet::BindKeys() {
	newActionMap("skijetToggle.sae");
	if ($SkiJet::KeyToggleMod == "")
		bindCommand(keyboard0, make, $SkiJet::KeyToggle, TO, "SkiJet::Toggle();");
	else
		bindCommand(keyboard0, make, $SkiJet::KeyToggleMod, $SkiJet::KeyToggle, TO, "SkiJet::Toggle();");
	newActionMap("skijet.sae");
	bindCommand(keyboard0, make, $SkiJet::KeyJet, TO, "SkiJet::KeyJet(1);");
	bindCommand(keyboard0, break, $SkiJet::KeyJet, TO, "SkiJet::KeyJet(0);");
}

function SkiJet::onConnected() {
	if (!$SkiJet::TogglePushed) {
		pushActionMap("skijetToggle.sae");
		$SkiJet::TogglePushed = true;
	}
}

function SkiJet::onLeaveServer() {
	SkiJet::KeysOff();
	if ($SkiJet::TogglePushed) {
		popActionMap("skijetToggle.sae");
		$SkiJet::TogglePushed = false;
	}
}

if ($pref::SkiJet::HighScore == "")
	$pref::SkiJet::HighScore = 0;
SkiJet::BindKeys();
SkiJet::MakeHUD();
Event::Attach(eventConnected, SkiJet::onConnected);
Event::Attach(eventLeaveServer, SkiJet::onLeaveServer);
echo("SkiJet loaded");

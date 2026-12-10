#pragma once

namespace Engine {
// 粒子の発生レシピ。単位を明示し、各演出を独立して調整できる。
struct ParticleEmissionTuning {
    float landingCount = 12.f;              // 着地の煙の粒数（個）
    float landingRadius = .35f;             // 着地の煙の半径（m）
    float landingHeight = .08f;             // 着地の煙の発生高さ（m）
    float landingWidth = .65f;              // 着地の煙の横幅（m）
    float landingThickness = .35f;          // 着地の煙の縦幅（m）
    float landingSpeed = .018f;             // 着地の煙の水平速度（m/frame）
    float landingRise = .004f;              // 着地の煙の上昇速度（m/frame）
    float landingLife = .55f;               // 着地の煙の寿命（秒）
    float rainDropCount = 3.f;              // 雨しぶきの粒数（個）
    float rainSplashWidth = .025f;          // 雨しぶきの横幅（m）
    float rainSplashHeight = .055f;         // 雨しぶきの縦幅（m）
    float rainSplashRise = .018f;           // 雨しぶきの上昇速度（m/frame）
    float rainSplashSpeedLift = .45f;       // 雨しぶき速度の上方向倍率（倍率）
    float rainSplashColorGain = 1.25f;      // 雨しぶきの明るさ（倍率）
    float rainSplashMinimumAlpha = .32f;    // 雨しぶきの最小不透明度（0-1）
    float snowPuffLift = .025f;             // 雪煙の発生高さ（m）
    float snowPuffWidth = .12f;             // 雪煙の横幅（m）
    float snowPuffHeight = .055f;           // 雪煙の縦幅（m）
    float snowPuffAlpha = .22f;             // 雪煙の不透明度（0-1）
    float snowPuffLife = .42f;              // 雪煙の寿命（秒）
    float snowFlakeCount = 4.f;             // 跳ねる雪片の粒数（個）
    float snowFlakeLift = .035f;            // 雪片の発生高さ（m）
    float snowFlakeSize = .035f;            // 雪片の大きさ（m）
    float snowFlakeSpeed = .006f;           // 雪片の初速度（m/frame）
    float snowFlakeMinimumAlpha = .5f;      // 雪片の最小不透明度（0-1）
    float contactCountBase = 5.f;           // 足元粒子の基本数（個）
    float contactCountGain = 6.f;           // 強さに対する足元粒子の増加（個/倍率）
    float contactRadiusBase = .06f;         // 足元粒子の基本半径（m）
    float contactRadiusSpread = .17f;       // 足元粒子の半径ばらつき（m）
    float contactSizeBase = .18f;           // 足元粒子の基本サイズ（m）
    float contactSizeSpread = .16f;         // 足元粒子のサイズばらつき（m）
    float contactHeight = .14f;             // 足元粒子の発生高さ（m）
    float contactHeightSpread = .1f;        // 足元粒子の高さばらつき（m）
    float contactWidthSpread = .4f;         // 足元粒子の幅ばらつき（倍率）
    float contactRadialSpeed = .65f;        // 足元粒子の放射速度（m/s）
    float contactBackSpeed = .7f;           // 足元粒子の後方速度（m/s）
    float contactRiseBase = .25f;           // 足元粒子の基本浮上速度（m/s）
    float contactRiseSpread = .4f;          // 足元粒子の浮上速度ばらつき（m/s）
    float contactShadeBase = .85f;          // 足元粒子の基本明るさ（倍率）
    float contactShadeSpread = .15f;        // 足元粒子の明るさばらつき（倍率）
    float contactLifeBase = .38f;           // 足元粒子の基本寿命（秒）
    float contactLifeSpread = .3f;          // 足元粒子の寿命ばらつき（秒）
    float contactChipRise = .7f;            // 足元の欠片の基本浮上速度（m/s）
    float contactChipRiseSpread = .8f;      // 足元の欠片の浮上速度ばらつき（m/s）
    float turnDustThreshold = .9f;          // 回転の煙が増える強さ（倍率）
    float turnDustSpread = .3f;             // 回転の煙の発生ばらつき（m）
    float turnDustHeight = .2f;             // 回転の煙の発生高さ（m）
    float turnDustSize = .38f;              // 回転の煙の基本サイズ（m）
    float turnDustSizeSpread = .22f;        // 回転の煙のサイズばらつき（m）
    float turnDustStretch = 1.3f;           // 回転の煙の横倍率（倍率）
    float turnDustFollow = .6f;             // 回転の煙への移動速度の影響（倍率）
    float turnDustRise = .4f;               // 回転の煙の基本浮上速度（m/s）
    float turnDustRiseSpread = .5f;         // 回転の煙の浮上速度ばらつき（m/s）
    float turnDustShade = .8f;              // 回転の煙の基本明るさ（倍率）
    float turnDustShadeSpread = .2f;        // 回転の煙の明るさばらつき（倍率）
    float turnDustLife = .6f;               // 回転の煙の基本寿命（秒）
    float turnDustLifeSpread = .4f;         // 回転の煙の寿命ばらつき（秒）
    float turnStoneThreshold = 1.3f;        // 回転の石片が増える強さ（倍率）
    float turnStoneDrop = .1f;              // 石片の発生位置を下げる幅（m）
    float turnStoneSize = .11f;             // 石片の基本サイズ（m）
    float turnStoneSizeSpread = .13f;       // 石片のサイズばらつき（m）
    float turnStoneStretch = .7f;           // 石片の基本縦倍率（倍率）
    float turnStoneStretchSpread = .5f;     // 石片の縦倍率ばらつき（倍率）
    float turnStoneScatter = .8f;           // 石片の水平散乱速度（m/s）
    float turnStoneFall = .2f;              // 石片の基本落下速度（m/s）
    float turnStoneFallSpread = .6f;        // 石片の落下速度ばらつき（m/s）
    float turnStoneLife = 1.f;              // 石片の基本寿命（秒）
    float turnStoneLifeSpread = .5f;        // 石片の寿命ばらつき（秒）
    float fireworkScale = .8f;              // 花火の基本大きさ（倍率）
    float fireworkScaleSpread = .5f;        // 花火の大きさのばらつき（倍率）
    float fireworkCount = 90.f;             // 花火の基本粒数（個）
    float fireworkCountSpread = 51.f;       // 花火の粒数ばらつき（個）
    float fireworkSparkSize = .12f;         // 花火の火花の初期サイズ（m）
    float fireworkHorizontalSpread = 1.25f; // 花火の横方向の広がり（倍率）
    float fireworkFlashSize = .35f;         // 花火の閃光の初期サイズ（m）
    float fireworkFlashAlpha = .9f;         // 花火の閃光の不透明度（0-1）
    float fireworkFlashLife = .42f;         // 花火の閃光の寿命（秒）
};

} // namespace Engine

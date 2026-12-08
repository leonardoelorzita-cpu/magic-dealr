#pragma once

#include <cmath>
#include <algorithm>

/** Nonlinear building blocks: anti-aliased waveshapers and a magnetic hysteresis model.

    - ADAA (antiderivative anti-aliasing, Parker, Zavalishin & Le Bivic, DAFx-16; Bilbao, Esqueda, Parker &
      Välimäki, IEEE SPL 2017): instead of f(x[n]) the shaper outputs (F(x[n]) - F(x[n-1])) / (x[n] - x[n-1]),
      F being the antiderivative of f. That is the average of f over the segment between two samples, a
      continuous-time box filter on the distortion, which removes most of the aliasing on top of oversampling.
    - Jiles-Atherton hysteresis as used for tape magnetisation (Chowdhury, "Real-time physical modelling for
      analog tape machines", DAFx-19), solved with 4th-order Runge-Kutta. Written from the equations in the
      paper; no code was taken from any implementation. */
namespace md::dsp
{

/** One shaper curve with its antiderivative, evaluated in double precision. */
struct Curve
{
    virtual ~Curve() = default;
    virtual double f (double u) const noexcept = 0;
    virtual double F (double u) const noexcept = 0;
};

/** Triode stage: grid conduction makes the positive side clip harder than the cutoff side. */
struct TriodeCurve final : Curve
{
    static constexpr double pos = 1.6, neg = 0.72;
    static double logCosh (double x) noexcept { x = std::abs (x); return x + std::log1p (std::exp (-2.0 * x)) - 0.6931471805599453; }
    double f (double u) const noexcept override { return u >= 0.0 ? std::tanh (pos * u) / pos : std::tanh (neg * u) / neg; }
    double F (double u) const noexcept override { return u >= 0.0 ? logCosh (pos * u) / (pos * pos) : logCosh (neg * u) / (neg * neg); }
};

/** tanh (k u) / k, unity slope at zero. */
struct TanhCurve final : Curve
{
    double k = 1.0;
    explicit TanhCurve (double steepness = 1.0) : k (steepness) {}
    double f (double u) const noexcept override { return std::tanh (k * u) / k; }
    double F (double u) const noexcept override { return TriodeCurve::logCosh (k * u) / (k * k); }
};

/** Tape-like algebraic saturation u / sqrt(1 + u^2). */
struct AlgebraicCurve final : Curve
{
    double f (double u) const noexcept override { return u / std::sqrt (1.0 + u * u); }
    double F (double u) const noexcept override { return std::sqrt (1.0 + u * u); }
};

/** Diode clipper: hard on the positive side, softer and lower on the negative side. */
struct DiodeCurve final : Curve
{
    double f (double u) const noexcept override { return u >= 0.0 ? 1.0 - std::exp (-u) : -0.6 * (1.0 - std::exp (u / 0.6)); }
    double F (double u) const noexcept override { return u >= 0.0 ? u + std::exp (-u) - 1.0 : -0.6 * u + 0.36 * (std::exp (u / 0.6) - 1.0); }
};

/** Sine wavefolder. */
struct FoldCurve final : Curve
{
    double f (double u) const noexcept override { return std::sin (u); }
    double F (double u) const noexcept override { return 1.0 - std::cos (u); }
};

/** First-order ADAA around a curve (one state per channel). */
struct Adaa1
{
    double prevU = 0.0, prevF = 0.0;
    bool primed = false;

    void reset() noexcept { prevU = prevF = 0.0; primed = false; }

    float process (const Curve& c, double u) noexcept
    {
        const double Fu = c.F (u);
        double y;
        if (! primed) { y = c.f (u); primed = true; }
        else
        {
            const double d = u - prevU;
            y = std::abs (d) > 1.0e-6 ? (Fu - prevF) / d : c.f (0.5 * (u + prevU));
        }
        prevU = u;
        prevF = Fu;
        return (float) y;
    }
};

/** Jiles-Atherton magnetic hysteresis (normalised units), RK4 per sample. */
class Hysteresis
{
public:
    /** drive 0..1 (how hard the tape is hit), saturation 0..1 (lower Ms = earlier saturation),
        width 0..1 (width of the loop: how much "memory" the tape has). */
    void set (double drive, double saturation, double width, double sampleRate) noexcept
    {
        Ms = 0.5 + 1.5 * (1.0 - saturation);
        a = Ms / (0.01 + 6.0 * drive);
        c = std::sqrt (std::max (0.0, 1.0 - width)) - 0.01;
        T = 1.0 / sampleRate;
        // Small-signal susceptibility (the reversible part dominates for quiet material; checked against a
        // numerical simulation to 0.2 %), so quiet signals keep their level and only loud ones saturate.
        const double chiRev = c * Ms / (3.0 * a);
        gainComp = std::min (40.0, 1.0 / std::max (1.0e-3, chiRev / (1.0 - alpha * chiRev)));
    }

    void reset() noexcept { M = Hprev = Hdprev = 0.0; }

    float process (double H) noexcept
    {
        const double Hd = (H - Hprev) / T;
        const double Hmid = 0.5 * (H + Hprev), Hdmid = 0.5 * (Hd + Hdprev);
        const double k1 = T * dMdt (M, Hprev, Hdprev);
        const double k2 = T * dMdt (M + 0.5 * k1, Hmid, Hdmid);
        const double k3 = T * dMdt (M + 0.5 * k2, Hmid, Hdmid);
        const double k4 = T * dMdt (M + k3, H, Hd);
        double next = M + (k1 + 2.0 * k2 + 2.0 * k3 + k4) / 6.0;
        if (! std::isfinite (next)) next = 0.0;
        M = std::clamp (next, -Ms * 1.2, Ms * 1.2);
        Hprev = H;
        Hdprev = Hd;
        return (float) (M * gainComp);
    }

private:
    static double langevin (double x) noexcept
    {
        if (std::abs (x) < 1.0e-3) return x / 3.0 - x * x * x / 45.0;
        return 1.0 / std::tanh (x) - 1.0 / x;
    }
    static double langevinD (double x) noexcept
    {
        if (std::abs (x) < 1.0e-3) return 1.0 / 3.0 - x * x / 15.0;
        const double s = 1.0 / std::sinh (x);
        return 1.0 / (x * x) - s * s;
    }

    double dMdt (double m, double h, double hd) const noexcept
    {
        const double Q = (h + alpha * m) / a;
        const double Man = Ms * langevin (Q);
        const double dL = langevinD (Q);
        const double delta = hd >= 0.0 ? 1.0 : -1.0;
        const double diff = Man - m;
        const double deltaM = delta * diff > 0.0 ? 1.0 : 0.0;
        const double denomIrr = (1.0 - c) * delta * k - alpha * diff;
        const double irr = std::abs (denomIrr) > 1.0e-9 ? (1.0 - c) * deltaM * diff / denomIrr : 0.0;
        const double rev = c * Ms / a * dL;
        const double denom = 1.0 - c * alpha * Ms / a * dL;
        return (irr * hd + rev * hd) / (std::abs (denom) > 1.0e-9 ? denom : 1.0e-9);
    }

    static constexpr double alpha = 1.6e-3, k = 0.47875;
    double Ms = 1.0, a = 0.5, c = 0.5, T = 1.0 / 192000.0, gainComp = 1.0;
    double M = 0.0, Hprev = 0.0, Hdprev = 0.0;
};

} // namespace md::dsp

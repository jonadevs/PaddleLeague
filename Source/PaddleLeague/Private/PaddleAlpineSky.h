#pragma once

// Cylindrical panorama for the two review courts. One turn, measured from the +X goal
// towards +Y. Pixel rows are equally spaced in elevation, from the zenith down to -15°.
// All dimensions are angular: the mountains stay far behind the fence during a wall run.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace PaddleAlpineSky
{
    constexpr int Width = 6144, Height = 1792;
    constexpr double Tau = 6.283185307179586;
    struct Pixel { uint8_t R, G, B, A; };
    struct Tint
    {
        double R, G, B;
        Pixel Pack() const
        {
            auto Byte = [](double X) { return static_cast<uint8_t>(std::clamp(X, 0., 255.)); };
            return {Byte(R), Byte(G), Byte(B), 255};
        }
    };
    inline Tint Blend(Tint A, Tint B, double T)
    {
        T = std::clamp(T, 0., 1.);
        return {A.R+(B.R-A.R)*T, A.G+(B.G-A.G)*T, A.B+(B.B-A.B)*T};
    }

    // Periodic value noise. Integer periods divide a full turn so the -X seam stays invisible.
    inline double Hash(int X, int Y)
    {
        uint32_t H = uint32_t(X)*0x9E3779B9u + uint32_t(Y)*0x85EBCA6Bu;
        H ^= H >> 16;
        H *= 0x7feb352du;
        H ^= H >> 15;
        return (H & 65535) / 32767.5 - 1.;
    }

    inline double Noise(double U, double V, int Period)
    {
        const double X = U * Period;
        const int I = int(std::floor(X)), J = int(std::floor(V));
        const double F = X-I, G = V-J;
        const int L = (I % Period + Period) % Period, R = (L+1) % Period;
        return (Hash(L,J)*(1-F)+Hash(R,J)*F)*(1-G) + (Hash(L,J+1)*(1-F)+Hash(R,J+1)*F)*G;
    }

    // The main massif has a saddle behind the goal and a sunlit summit to its right.
    inline double Ridge(double U, double Depth)
    {
        double H = 0.245 + .055*Noise(U,4,19);
        for (const auto& Peak : {std::pair{-0.57,0.45}, {-0.35,0.40}, {-0.21,0.38}, {0.245,0.433}, {0.57,0.365}, {0.94,0.405}})
        {
            const double D = std::remainder(U*Tau - Peak.first, Tau);
            H = std::max(H, Peak.second - std::abs(D)*0.81);
        }
        double A = .077;
        for (int K=12; K<=1536; K*=2, A*=.575)
            H += A * Noise(U, 17+Depth*K*.14, K);
        return H;
    }

    // Keep cloud opacity on a separate, wrapping sheet. The sky material can
    // drift it behind the ridge without moving the mountains or the sunset.
    constexpr int CloudWidth = Width/3, CloudHeight = (Height+2)/3;
    inline std::vector<Pixel> PaintClouds(bool Dusk)
    {
        std::vector<Pixel> Pixels(CloudWidth*CloudHeight);
        const Tint Peach = Dusk ? Tint{255,166,101} : Tint{255,218,162};
        const Pixel Color = Blend(Peach, {255,250,242}, Dusk ? .08 : .62).Pack();
        for (int X=0; X<CloudWidth; ++X)
        {
            const double U = double(X)/CloudWidth;
            const double Sun = std::cos(U*Tau+1.04);
            for (int Y=0; Y<CloudHeight; ++Y)
            {
                const double E = (.25-double(Y)/CloudHeight*Height/Width)*Tau;
                const double V = E*21 + Sun*1.5;
                const double C = Noise(U,V,11) + .43*Noise(U,V*3,37) + .19*Noise(U,V*8,84)
                    + .1*Noise(U,V*19,217);
                const double Cover = std::min((1.14-E)*4., Dusk ? (C>.45 ? .83 : C>.32 ? .36 : 0.) : (C-.2)*1.45);
                auto& P = Pixels[Y*CloudWidth+X];
                P = Color;
                P.A = static_cast<uint8_t>(std::clamp(Cover, 0., 1.)*255.);
            }
        }
        return Pixels;
    }

    inline std::vector<Pixel> Paint(bool Dusk)
    {
        std::vector<Pixel> Pixels(Width*Height);
        const Tint Peach = Dusk ? Tint{255,166,101} : Tint{255,218,162};
        const Tint Violet = Dusk ? Tint{121,103,183} : Tint{103,162,210};
        const Tint Snow = Dusk ? Tint{255,186,122} : Tint{255,239,210};
        const Tint Rock = Dusk ? Tint{51,48,115} : Tint{72,89,116};
        for (int X=0; X<Width; ++X)
        {
            const double U = double(X)/Width;
            const double Sun = std::cos(U*Tau+1.04);
            // Alpha is the fixed sky mask. Every terrain layer occludes clouds.
            auto Put = [&](int Y, Tint Color)
            {
                auto& P = Pixels[Y*Width+X];
                P = Color.Pack();
                P.A = 0;
            };
            auto Row = [](double Elevation) { return std::clamp(int(Width*(.25-Elevation/Tau)), 0, Height-1); };
            for (int Y=0; Y<Height; ++Y)
            {
                const double E = (.25-double(Y)/Width)*Tau;
                const double Warm = std::max(0., Sun)*std::max(0., 1.-std::abs(E-.22)*1.8);
                Tint Sky = Blend(Dusk ? Tint{251,151,154} : Tint{253,232,207}, Violet, E*1.72);
                Sky = Blend(Sky, Dusk ? Tint{45,43,102} : Tint{38,93,164}, (E-.48)*.96);
                Sky = Blend(Sky, Peach, Warm*Warm);
                Pixels[Y*Width+X] = Sky.Pack();
            }

            // Stack receding spurs, lighting the facets facing the sunset. Sliding the
            // profile outwards with depth produces rock ribs and narrow snow gullies.
            int Last = 0;
            for (int Step=0; Step<=164; ++Step)
            {
                const double D = Step/164.;
                const double V = U + .021*D*std::sin(U*Tau*9) + .009*Noise(U,D*2,74);
                const double H = Ridge(V,D)-D*.57;
                const int Y = Row(.39*H);
                if (Step==0) Last = Y;
                if (Y<=Last) continue;
                const double Slope = (Ridge(V+.00032,D)-Ridge(V-.00032,D))*170.;
                const double Light = std::clamp(.42 + Slope*.62,0.,1.);
                const double Ice = (H-.238)*12. + Noise(V,D*7,61)*.52 - std::abs(Slope)*.63;
                const double Band = Dusk ? (Light>.68 ? 1. : Light>.35 ? .36 : .04) : Light;
                const Tint Stone = Blend(Rock, Dusk ? Tint{223,107,117} : Tint{183,155,134}, Band*.87);
                const Tint Frost = Blend(Dusk ? Tint{146,148,235} : Tint{158,187,218}, Snow, Band);
                Tint Color = Blend(Stone, Frost, Dusk ? double(Ice>.47) : Ice);
                Color = Blend(Color, Dusk ? Tint{126,107,185} : Tint{163,184,197}, (.25-H)*2.3);
                for (int J=Last; J<Y; ++J) Put(J,Color);
                Last = Y;
                if (H<-.052) break;
            }
            // Foreground wooded foothills. Separate frequencies keep clear open valleys.
            for (int Layer=0; Layer<3; ++Layer)
            {
                const double H = .078-.021*Layer + .033*Noise(U,42+Layer,10)
                    + .017*Noise(U,24+Layer,27) + .007*Noise(U,50+Layer,147)
                    + .003*Hash(X,Layer);
                const Tint Base = Dusk ? Tint{26,49,94} : Tint{31,62,62};
                const Tint Haze = Dusk ? Tint{120,114,198} : Tint{156,178,188};
                for (int Y=Row(H); Y<Height; ++Y)
                {
                    const double Glade = Noise(U,Y*.042,143) + Noise(U,Y*.18,753)*.54;
                    double T = .48-.2*Layer + .115*Glade + .24*Noise(U,Y*.009,26);
                    if (Dusk) T = std::floor(T*7.)/7.;
                    Put(Y,Blend(Base,Haze,T));
                }
            }
        }
        return Pixels;
    }
}

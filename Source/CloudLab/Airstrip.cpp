#include "CloudLabMode.h"

#include "Camera/CameraActor.h"
#include "PaintedMesh.h"

namespace
{
struct FieldMesh : CloudLab::PaintedMesh
{
    // Local distances in metres, measured from the camera along the runway.
    void Face(FVector Point, FVector U, FVector V, FColor PaintColour)
    {
        const FVector N = FVector::CrossProduct(U,V).GetSafeNormal();
        const int32 A = Positions.Num();
        for (auto P : {Point-U-V,Point+U-V,Point+U+V,Point-U+V})
        {
            Positions.Add(P*100);
            Normals.Add(N);
            Paint.Add(PaintColour);
        }
        Indices.Append({A,A+2,A+1,A,A+3,A+2});
    }

    void Pad(double X,double Y,double H,double L,double W,FColor Colour)
    {
        Face({X,Y,H},{L*.5,0,0},{0,W*.5,0},Colour);
    }

    void Box(FVector Bottom,FVector Extent,FColor Colour)
    {
        const FVector X(Extent.X*.5,0,0), Y(0,Extent.Y*.5,0), Z(0,0,Extent.Z*.5);
        Face(Bottom+2*Z,X,Y,Colour);
        Face(Bottom+X+Z,Y,Z,Colour);
        Face(Bottom-X+Z,Z,Y,Colour);
        Face(Bottom+Y+Z,Z,X,Colour);
        Face(Bottom-Y+Z,X,Z,Colour);
    }

    void Build()
    {
        const FColor White(179,187,185,0), Coal(10,14,19,0), Red(168,17,5,0), Yellow(178,94,5,0);
        const FColor Warm(250,142,31), Lens(252,233,182);
        Pad(428,0,-.25,1080,552,FColor(19,37,14,0));
        Pad(428,0,-.05,932,32,FColor(17,22,24,0));
        Pad(428,0,0,931,26,FColor(10,12,14,0));
        Pad(18,0,.022,1.65,25,White);
        for (int I=0; I<22; ++I)
        {
            const double X = 52+40*I;
            Pad(X,0,.023,19,.48,White);
            Pad(X+10,0,.018,.07,24,Coal);
        }
        for (int Side : {-1,1})
        {
            Pad(425,12*Side,.037,925,.22,White);
            for (int I=0; I<5; ++I)
                Pad(10,(1.8+2.05*I)*Side,.024,11,1.08,White);
            for (int I=0; I<36; ++I)
            {
                // Regular spacing reveals the contrast falloff in ground fog.
                const double X = (I+1)*25, Y = Side*13.6;
                Box({X,Y,-.1},{.49,.49,.26},Coal);
                Box({X,Y,.16},{.16,.16,.34},Yellow);
                Box({X,Y,.50},{.30,.30,.21},I<4 ? Warm : Lens);
                Box({X,Side*18.,-.26},{.48,.48,1.4},White);
                Box({X,Side*18.,1.14},{.48,.48,.52},Red);
            }
            Pad(131,6*Side,.04,23,3,White);
        }
        // A row of approach structures and alternating red and white day marks.
        for (double X : {44.,142.,329.,645.})
        {
            const double Y = -24;
            Box({X,Y,-.25},{2,2,.45},Coal);
            for (int I=0; I<7; ++I)
                Box({X,Y,.20+1.5*I},{.60,.60,1.5},I%2?White:Red);
            Box({X,Y,10.7},{.62,4.7,.24},Coal);
            for (int I=-2; I<=2; ++I) Box({X,Y+I,10.94},{.46,.42,.46},Warm);
        }
        for (double X : {92.,185.,376.})
        {
            const double Y = 54;
            Box({X,Y,-.25},{33,23,8},FColor(53,69,77,0));
            Box({X,Y,7.75},{33.8,23.8,.5},Coal);
            Box({X,Y,6.6},{33.6,23.6,.5},Yellow);
            Box({X-16.52,Y,0},{.19,15,5.8},Coal);
            for (int I=-3; I<=3; ++I)
                Box({X-16.7,Y+I*1.93,4.8},{.25,1.67,.43},Warm);
        }
        Box({225,37,0},{5,5,16},Coal);
        Box({225,37,15.4},{11,11,.8},White);
        Box({225,37,16.2},{9,9,3},FColor(10,28,31,0));
        Box({225,37,19.2},{11,11,.75},Coal);
        Box({225,37,19.95},{.3,.3,5},Red);
        Box({225,37,24.95},{.5,.5,.5},Warm);
    }
};
}

void ACloudLabMode::AirfieldView()
{
    if (!Airfield)
    {
        FieldMesh Field;
        Field.Build();
        Airfield = Field.Spawn(GetWorld());
        Airfield->SetActorLocation(FVector(-43000,0,1780));
    }
    Airfield->SetActorHiddenInGame(false);
    const FVector Eye(-43000,0,2200);
    Camera->SetActorLocationAndRotation(Eye,FRotator(-6,0,0));
    // Virtual beams run horizontally over the centreline at eye height,
    // independent of where the player looks.
    RunwayTargets.Reset(3);
    for (const double Metres : {100.,200.,400.})
        RunwayTargets.Add(Eye+FVector(Metres*100,0,0));
}

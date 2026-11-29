#include "LobbyGameMode.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/PlayerController.h"
#include "Engine/Engine.h"
#include "MultiplayerSessions.h"

void ALobbyGameMode::PostLogin(APlayerController* NewPlayer)
{
    Super::PostLogin(NewPlayer);
    const APlayerState* State = NewPlayer ? NewPlayer->GetPlayerState<APlayerState>() : nullptr;
    const FString Name = State ? State->GetPlayerName() : TEXT("Unknown");
    const int32 Count = GameState ? GameState->PlayerArray.Num() : 0;
    UE_LOG(LogMultiplayerSessions, Log, TEXT("%s joined; lobby players=%d"), *Name, Count);
    if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 10.f, FColor::Yellow, FString::Printf(TEXT("%s joined; players=%d"), *Name, Count));
}

void ALobbyGameMode::Logout(AController* Exiting)
{
    const APlayerState* State = Exiting ? Exiting->GetPlayerState<APlayerState>() : nullptr;
    const FString Name = State ? State->GetPlayerName() : TEXT("Unknown");
    int32 Remaining = 0;
    if (GameState)
    {
        for (const APlayerState* Player : GameState->PlayerArray)
        {
            if (IsValid(Player) && Player != State) ++Remaining;
        }
    }
    Super::Logout(Exiting);
    UE_LOG(LogMultiplayerSessions, Log, TEXT("%s left; remaining lobby players=%d"), *Name, Remaining);
    if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 10.f, FColor::Yellow, FString::Printf(TEXT("%s left; players=%d"), *Name, Remaining));
}

#include "Menu.h"
#include "Components/Button.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/PackageName.h"
#include "MultiplayerSessions.h"
#include "MultiplayerSessionsSubsystem.h"
#include "OnlineSessionSettings.h"

void UMenu::MenuSetup(int32 InNumPublicConnections, FString InMatchType, FString InLobbyPath)
{
    UnbindSessionDelegates();
    PathToLobby = InLobbyPath.Contains(TEXT("?listen")) ? InLobbyPath : InLobbyPath + TEXT("?listen");
    NumPublicConnections = InNumPublicConnections;
    MatchType = InMatchType;
    if (!IsInViewport()) AddToViewport();
    SetVisibility(ESlateVisibility::Visible);
    SetIsEnabled(true);
    SetButtonsEnabled(true);
    APlayerController* PC = GetOwningPlayer();
    if (!PC && GetGameInstance()) PC = GetGameInstance()->GetFirstLocalPlayerController();
    if (PC)
    {
        FInputModeUIOnly InputMode;
        InputMode.SetWidgetToFocus(TakeWidget());
        InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        PC->SetInputMode(InputMode);
        PC->SetShowMouseCursor(true);
    }
    MultiplayerSessionsSubsystem = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMultiplayerSessionsSubsystem>() : nullptr;
    if (MultiplayerSessionsSubsystem)
    {
        MultiplayerSessionsSubsystem->MultiplayerOnCreateSessionComplete.AddUniqueDynamic(this, &ThisClass::OnCreateSession);
        MultiplayerSessionsSubsystem->MultiplayerOnFindSessionsComplete.AddUObject(this, &ThisClass::OnFindSessions);
        MultiplayerSessionsSubsystem->MultiplayerOnJoinSessionComplete.AddUObject(this, &ThisClass::OnJoinSession);
        MultiplayerSessionsSubsystem->MultiplayerOnDestroySessionComplete.AddUniqueDynamic(this, &ThisClass::OnDestroySession);
        MultiplayerSessionsSubsystem->MultiplayerOnStartSessionComplete.AddUniqueDynamic(this, &ThisClass::OnStartSession);
    }
    else MPDebug(FString::Printf(TEXT("MenuSetup: subsystem unavailable")), true);
    MPDebug(FString::Printf(TEXT("[MENU] Setup: subsystem=%d hostButton=%d joinButton=%d target=%s"), IsValid(MultiplayerSessionsSubsystem), IsValid(HostButton), IsValid(JoinButton), *MatchType));
}

bool UMenu::Initialize()
{
    if (!Super::Initialize()) return false;
    if (HostButton) HostButton->OnClicked.AddUniqueDynamic(this, &ThisClass::HostButtonClicked);
    if (JoinButton) JoinButton->OnClicked.AddUniqueDynamic(this, &ThisClass::JoinButtonClicked);
    return true;
}

void UMenu::UnbindSessionDelegates()
{
    if (!IsValid(MultiplayerSessionsSubsystem)) return;
    MultiplayerSessionsSubsystem->MultiplayerOnCreateSessionComplete.RemoveDynamic(this, &ThisClass::OnCreateSession);
    MultiplayerSessionsSubsystem->MultiplayerOnFindSessionsComplete.RemoveAll(this);
    MultiplayerSessionsSubsystem->MultiplayerOnJoinSessionComplete.RemoveAll(this);
    MultiplayerSessionsSubsystem->MultiplayerOnDestroySessionComplete.RemoveDynamic(this, &ThisClass::OnDestroySession);
    MultiplayerSessionsSubsystem->MultiplayerOnStartSessionComplete.RemoveDynamic(this, &ThisClass::OnStartSession);
}

void UMenu::NativeDestruct()
{
    UnbindSessionDelegates();
    MultiplayerSessionsSubsystem = nullptr;
    APlayerController* PC = GetOwningPlayer();
    if (!PC && GetGameInstance()) PC = GetGameInstance()->GetFirstLocalPlayerController();
    if (PC && PC->IsLocalController())
    {
        PC->SetInputMode(FInputModeGameOnly());
        PC->SetShowMouseCursor(false);
    }
    Super::NativeDestruct();
}

void UMenu::SetButtonsEnabled(bool bEnabled)
{
    if (HostButton) HostButton->SetIsEnabled(bEnabled);
    if (JoinButton) JoinButton->SetIsEnabled(bEnabled);
}

void UMenu::OnCreateSession(bool bWasSuccessful)
{
    bWaitingForHost = false;
    UWorld* World = GetWorld();
    if (bWasSuccessful && World)
    {
        MPDebug(FString::Printf(TEXT("Session created; ServerTravel: %s"), *PathToLobby), false);
        if (World->ServerTravel(PathToLobby))
        {
            MenuTearDown();
            return;
        }
    }
    MPDebug(FString::Printf(TEXT("CreateSession or ServerTravel failed")), true);
    if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red, TEXT("Create session or server travel failed"));
    if (bWasSuccessful && MultiplayerSessionsSubsystem) MultiplayerSessionsSubsystem->DestroySession();
    else SetButtonsEnabled(true);
}

void UMenu::OnFindSessions(const TArray<FOnlineSessionSearchResult>& SessionResults, bool bWasSuccessful)
{
    MPDebug(FString::Printf(TEXT("Menu search: success=%d, results=%d, target=%s"), bWasSuccessful, SessionResults.Num(), *MatchType), false);
    if (bWasSuccessful && MultiplayerSessionsSubsystem)
    {
        int32 Index = 0;
        for (const FOnlineSessionSearchResult& Result : SessionResults)
        {
            FString SettingsValue;
            Result.Session.SessionSettings.Get(FName(TEXT("MatchType")), SettingsValue);
            ++Index;
            UE_LOG(LogMultiplayerSessions, Log, TEXT("[J04] Result %d: match=%s valid=%d open=%d ping=%d"), Index, *SettingsValue, Result.IsValid(), Result.Session.NumOpenPublicConnections, Result.PingInMs);
            if (Index <= 5) MPDebug(FString::Printf(TEXT("[J04] Result %d: match=%s open=%d"), Index, *SettingsValue, Result.Session.NumOpenPublicConnections));
            if (Result.IsValid() && Result.Session.SessionSettings.Get(FName(TEXT("MatchType")), SettingsValue) && SettingsValue == MatchType)
            {
                MPDebug(FString::Printf(TEXT("Matching session found; joining")), false);
                MultiplayerSessionsSubsystem->JoinSession(Result);
                return;
            }
        }
    }
    MPDebug(FString::Printf(TEXT("No matching session or search failed")), true);
    if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Yellow, TEXT("No matching session found"));
    SetButtonsEnabled(true);
}

void UMenu::OnJoinSession(EOnJoinSessionCompleteResult::Type Result)
{
    MPDebug(FString::Printf(TEXT("[J07] Menu join callback: %d"), static_cast<int32>(Result)), Result != EOnJoinSessionCompleteResult::Success);
    if (Result != EOnJoinSessionCompleteResult::Success)
    {
        MPDebug(FString::Printf(TEXT("Join failed: %d"), static_cast<int32>(Result)), true);
        if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red, FString::Printf(TEXT("Join failed: %d"), static_cast<int32>(Result)));
        SetButtonsEnabled(true);
        return;
    }
    FString Address;
    APlayerController* PC = GetOwningPlayer();
    if (!PC && GetGameInstance()) PC = GetGameInstance()->GetFirstLocalPlayerController();
    MPDebug(FString::Printf(TEXT("[J08] Controller=%d local=%d subsystem=%d"), IsValid(PC), PC && PC->IsLocalController(), IsValid(MultiplayerSessionsSubsystem)));
    if (MultiplayerSessionsSubsystem && PC && PC->IsLocalController() && MultiplayerSessionsSubsystem->ResolveConnectString(Address))
    {
        MPDebug(FString::Printf(TEXT("Join succeeded; ClientTravel: %s"), *Address), false);
        MPDebug(TEXT("[J10] Calling ClientTravel; waiting for network connection"));
        PC->ClientTravel(Address, ETravelType::TRAVEL_Absolute);
        MenuTearDown();
        return;
    }
    MPDebug(FString::Printf(TEXT("Join succeeded but connection address or controller is invalid")), true);
    if (MultiplayerSessionsSubsystem) MultiplayerSessionsSubsystem->DestroySession();
    else SetButtonsEnabled(true);
}

void UMenu::OnDestroySession(bool bWasSuccessful)
{
    MPDebug(FString::Printf(TEXT("Menu destroy callback: %d"), bWasSuccessful), false);
    // During host recreation, the create callback owns the button state.
    if (!bWaitingForHost) SetButtonsEnabled(true);
}

void UMenu::OnStartSession(bool bWasSuccessful)
{
    MPDebug(FString::Printf(TEXT("Menu start callback: %d"), bWasSuccessful), false);
}

void UMenu::HostButtonClicked()
{
    MPDebug(FString::Printf(TEXT("[H01] Host clicked; map=%s; match=%s"), *PathToLobby, *MatchType));
    if (!MultiplayerSessionsSubsystem)
    {
        MPDebug(FString::Printf(TEXT("Host: subsystem unavailable")), true);
        SetButtonsEnabled(true);
        return;
    }
    FString MapPath = PathToLobby;
    int32 OptionsIndex;
    if (MapPath.FindChar(TEXT('?'), OptionsIndex)) MapPath.LeftInline(OptionsIndex);
    if (!FPackageName::DoesPackageExist(MapPath))
    {
        MPDebug(FString::Printf(TEXT("Host: lobby map does not exist: %s"), *MapPath), true);
        SetButtonsEnabled(true);
        return;
    }
    bWaitingForHost = true;
    SetButtonsEnabled(false);
    MultiplayerSessionsSubsystem->CreateSession(NumPublicConnections, MatchType);
}

void UMenu::JoinButtonClicked()
{
    MPDebug(TEXT("[J01] Join button clicked"));
    if (!MultiplayerSessionsSubsystem)
    {
        MPDebug(FString::Printf(TEXT("Join: subsystem unavailable")), true);
        SetButtonsEnabled(true);
        return;
    }
    SetButtonsEnabled(false);
    MultiplayerSessionsSubsystem->FindSessions(10000);
}

void UMenu::MenuTearDown()
{
    RemoveFromParent();
}

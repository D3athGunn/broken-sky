// The development client's end of Tools/Online/login_test.py. No console or script carries typed input.
#include "BSUISubsystem.h"

#if !BS_PUBLIC_BUILD
#include "BSNet.h"
#include "BSPlayerState.h"
#include "BSUIOnlineEnd.h"
#include "EngineUtils.h"
#include "InputCoreTypes.h"
#include "Misc/Parse.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "UnrealClient.h"

namespace
{
	int32 LoginProofPort()
	{
		int32 Port = 0;
		if (FApp::IsUnattended() && FParse::Param(FCommandLine::Get(), TEXT("BSNetTests")))
		{
			FParse::Value(FCommandLine::Get(), TEXT("BSLoginProof="), Port);
		}
		return Port > 1024 && Port <= 65535 ? Port : 0;
	}

	void LoginInput(UBSUISubsystem& UI, const FString& Command, const FString& Value, int32 Port)
	{
		using Act = EBSAccountAction;
		const FBSUIModel& M = UI.GetModel();
		if (Command == TEXT("quit"))
		{
			FPlatformMisc::RequestExit(false, TEXT("Title test finished"));
			return;
		}
		if (Command == TEXT("shot"))
		{
			for (TCHAR C : Value)
			{
				if (!FChar::IsAlnum(C)) return;
			}
			if (!Value.IsEmpty() && Value.Len() < 32 && (M.TitlePassword.IsEmpty() || M.Account.Page == EBSAccountPage::Confirm) && M.Account.Code.IsEmpty())
			{
				const FString Path = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Online"), FString::Printf(TEXT("login-%d"), Port), Value + TEXT(".png"));
				FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(Path), true, false);
			}
			return;
		}
		if (Command == TEXT("leave") && FBSNet::IsJoinedClient(UI.GetWorld()))
		{
			UI.ShowTitle(true);
			return;
		}
		if (Command == TEXT("close"))
		{
			if (UBSOnlineEndSubsystem* End = UBSOnlineEndSubsystem::Get(&UI)) End->CloseWindow();
			return;
		}
		if (!M.bTitle || !FSlateApplication::IsInitialized()) return;
		FSlateApplication& Slate = FSlateApplication::Get();
		if (Command == TEXT("type"))
		{
			for (TCHAR C : Value) Slate.ProcessKeyCharEvent(FCharacterEvent(C, FModifierKeysState(), 0, false));
		}
		else if (Command == TEXT("key"))
		{
			const FKey Key = Value == TEXT("Enter") ? EKeys::Enter : Value == TEXT("Tab") ? EKeys::Tab : Value == TEXT("Escape") ? EKeys::Escape : EKeys::BackSpace;
			const FKeyEvent Event(Key, FModifierKeysState(), 0, false, 0, 0);
			Slate.ProcessKeyDownEvent(Event);
			Slate.ProcessKeyUpEvent(Event);
		}
		else if (Command == TEXT("register")) UI.AccountAction(Act::Register);
		else if (Command == TEXT("forgot")) UI.AccountAction(Act::Forgot);
		else if (Command == TEXT("resend")) UI.AccountAction(Act::Resend);
		else if (Command == TEXT("solo")) UI.AccountAction(Act::Solo);
		else if (Command == TEXT("refresh")) UI.AccountAction(Act::Refresh);
		else if (Command == TEXT("new")) UI.AccountAction(Act::NewHero);
		else if (Command == TEXT("choose")) UI.AccountAction(Act::Choose, FCString::Atoi(*Value));
		else if (Command == TEXT("logout")) UI.TitleLogout();
		else if (Command == TEXT("door"))
		{
			const int32 GamePort = FCString::Atoi(*Value);
			if (GamePort > 1024 && GamePort <= 65535)
			{
				UI.GetWorld()->GetFirstPlayerController()->ClientTravel(FString::Printf(TEXT("127.0.0.1:%d"), GamePort), TRAVEL_Absolute);
			}
		}
	}
}

// At most one local request per client. The reply supplies just one action. No address, code, password,
// ticket or session is ever copied out of the UI. A reply for a world which has ended cannot drive a new one.
void BSLoginProofTick(UBSUISubsystem* UI)
{
	static const int32 Port = LoginProofPort();
	static double Next = 0.;
	static bool bWaiting = false;
	static int32 Ack = 0;
	if (!Port || bWaiting || FPlatformTime::Seconds() < Next || !UI->HasHud()) return;
	UWorld* World = UI->GetWorld();
	APlayerController* PC = World->GetFirstPlayerController();
	if (!PC || !PC->GetPawn()) return;
	const FBSUIModel& M = UI->GetModel();
	const FBSAccountTitle& A = M.Account;
	const TSharedRef<FJsonObject> State = MakeShared<FJsonObject>();
	const TCHAR* Pages[] = { TEXT("local"), TEXT("login"), TEXT("register"), TEXT("confirm"), TEXT("forgot"), TEXT("reset"), TEXT("realms"), TEXT("heroes"), TEXT("retry") };
	const bool bOnline = FBSNet::IsJoinedClient(World);
	State->SetNumberField(TEXT("ack"), Ack);
	State->SetStringField(TEXT("page"), bOnline ? TEXT("world") : !M.bTitle ? TEXT("away") : M.TitlePage == 1 ? TEXT("new") :
		!A.Active() && M.bTitleLoggedIn ? TEXT("localheroes") : Pages[static_cast<int32>(A.Page)]);
	State->SetNumberField(TEXT("field"), M.TitleField);
	State->SetBoolField(TEXT("busy"), A.bBusy || A.bChecking || A.CheckAt > 0.);
	State->SetBoolField(TEXT("free"), A.bFree);
	State->SetBoolField(TEXT("cleared"), M.TitlePassword.IsEmpty() && A.Code.IsEmpty());
	State->SetNumberField(TEXT("wait"), FMath::Max(0., A.RetryAt - M.Now));
	State->SetStringField(TEXT("notice"), A.Message(M.Now));
	State->SetStringField(TEXT("name"), M.TitleChoice.Name);
	State->SetNumberField(TEXT("count"), A.Heroes.Num());
	FString Realms;
	for (const FBSRealmRow& R : A.Realms) Realms += FString::FromInt(R.Id) + TEXT(" ");
	State->SetStringField(TEXT("realms"), Realms);
	if (const UBSOnlineEndSubsystem* End = UBSOnlineEndSubsystem::Get(UI); End && End->IsShown())
	{
		State->SetStringField(TEXT("door"), UBSOnlineEndSubsystem::IdOf(End->GetLast()));
	}
	if (bOnline)
	{
		FString Others;
		for (TActorIterator<ABSPlayerState> It(World); It; ++It)
		{
			if (It->HasHero() && It->GetPawn())
			{
				if (*It == PC->GetPlayerState<ABSPlayerState>()) State->SetStringField(TEXT("self"), It->GetHero().Name);
				else Others += It->GetHero().Name + TEXT(" ");
			}
		}
		State->SetStringField(TEXT("seen"), Others);
	}
	FString Text;
	FJsonSerializer::Serialize(State, TJsonWriterFactory<>::Create(&Text));
	const TSharedRef<IHttpRequest> Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(FString::Printf(TEXT("http://127.0.0.1:%d/state"), Port));
	Request->SetVerb(TEXT("POST"));
	Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
	Request->SetContentAsString(Text);
	Request->SetTimeout(3.f);
	Request->OnProcessRequestComplete().BindLambda([Weak = TWeakObjectPtr<UBSUISubsystem>(UI)](FHttpRequestPtr, FHttpResponsePtr Response, bool bOK)
	{
		bWaiting = false;
		if (!bOK || !Weak.IsValid() || !Response.IsValid()) return;
		TSharedPtr<FJsonObject> Step;
		int32 Number = 0;
		FString Command, Value;
		if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Response->GetContentAsString()), Step) && Step.IsValid() &&
			Step->TryGetNumberField(TEXT("step"), Number) && Number > Ack && Step->TryGetStringField(TEXT("command"), Command))
		{
			Ack = Number;
			Step->TryGetStringField(TEXT("value"), Value);
			LoginInput(*Weak.Get(), Command, Value, Port);
		}
	});
	Next = FPlatformTime::Seconds() + 0.2;
	bWaiting = true;
	Request->ProcessRequest();
}
#endif

#include "BangoActorRegistry.h"

#include "BangoIDActorComponent.h"
#include "BangoEntity.h"
#include "Components/ActorComponent.h"
#include "BangoTypes.h"
#include "BangoLog.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Misc/Guid.h"
#include "UObject/Package.h"

UBangoActorRegistry* UBangoActorRegistry::Get(const UObject* WorldContext)
{
	if (!WorldContext || !GEngine)
	{
		return nullptr;
	}
	UWorld* World = GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull);
	return World ? World->GetSubsystem<UBangoActorRegistry>() : nullptr;
}

bool UBangoActorRegistry::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

bool UBangoActorRegistry::IsTakenByAnother(FName Name, const UObject* Object) const
{
	const TWeakObjectPtr<UObject>* Existing = Objects.Find(Name);
	const UObject* ExistingObject = Existing ? Existing->Get() : nullptr;
	return ExistingObject && ExistingObject != Object;
}

namespace BangoActorRegistryPrivate
{
	/** Hooks added by other plugins, in the order they were added. */
	template <typename FunctionType>
	struct THooks
	{
		TArray<TPair<FDelegateHandle, FunctionType>> Entries;

		FDelegateHandle Add(FunctionType Function)
		{
			check(IsInGameThread());
			const FDelegateHandle Handle(FDelegateHandle::GenerateNewHandle);
			Entries.Emplace(Handle, MoveTemp(Function));
			return Handle;
		}
		void Remove(FDelegateHandle Handle)
		{
			check(IsInGameThread());
			Entries.RemoveAll([Handle](const TPair<FDelegateHandle, FunctionType>& Entry) { return Entry.Key == Handle; });
		}
		/** A copy, so a hook that adds or removes one while it's asked doesn't upset the loop. */
		TArray<FunctionType> Get() const
		{
			TArray<FunctionType> Out;
			for (const TPair<FDelegateHandle, FunctionType>& Entry : Entries)
			{
				if (Entry.Value)
				{
					Out.Add(Entry.Value);
				}
			}
			return Out;
		}
	};
	/** A namer, and the plugin it speaks for. */
	struct FSourcedNamer
	{
		FName Source;
		FBangoEntityNamer Namer;
		explicit operator bool() const { return static_cast<bool>(Namer); }
	};
	static THooks<FSourcedNamer>& Namers() { static THooks<FSourcedNamer> Hooks; return Hooks; }
	static THooks<FBangoEntityNameLister>& Listers() { static THooks<FBangoEntityNameLister> Hooks; return Hooks; }

	/** How people are shown Object: an actor's name as the Outliner shows it; a component's actor's, and its name. */
	static FString GetObjectDisplayName(const UObject* Object)
	{
		if (const AActor* Actor = Cast<AActor>(Object))
		{
			return Actor->GetActorNameOrLabel();
		}
		const UActorComponent* Component = Cast<UActorComponent>(Object);
		const AActor* Owner = Component ? Component->GetOwner() : nullptr;
		return Owner ? FString::Printf(TEXT("%s (%s)"), *Owner->GetActorNameOrLabel(), *Component->GetName()) : GetNameSafe(Object);
	}

	/** A name a plugin gives, which a script can write after `@`. */
	static bool IsPluginName(FName Name)
	{
		return Bango::GetEntityIDKind(Name) == Bango::EBangoEntityIDKind::Named;
	}
}

FDelegateHandle UBangoActorRegistry::AddEntityNamer(FName Source, FBangoEntityNamer Namer)
{
	return BangoActorRegistryPrivate::Namers().Add({ Source, MoveTemp(Namer) });
}
void UBangoActorRegistry::RemoveEntityNamer(FDelegateHandle Handle) { BangoActorRegistryPrivate::Namers().Remove(Handle); }
FDelegateHandle UBangoActorRegistry::AddEntityNameLister(FBangoEntityNameLister Lister) { return BangoActorRegistryPrivate::Listers().Add(MoveTemp(Lister)); }
void UBangoActorRegistry::RemoveEntityNameLister(FDelegateHandle Handle) { BangoActorRegistryPrivate::Listers().Remove(Handle); }

void UBangoActorRegistry::GetListedEntityNames(TArray<FBangoEntityNameInfo>& OutNames)
{
	OutNames.Reset();
	for (const FBangoEntityNameLister& Lister : BangoActorRegistryPrivate::Listers().Get())
	{
		TArray<FBangoEntityNameInfo> Listed;
		Lister(Listed);
		for (FBangoEntityNameInfo& Info : Listed)
		{
			// Names are the same whatever their case: `hojo` and `HoJo` are one, and the first lister's spelling is kept.
			if (!BangoActorRegistryPrivate::IsPluginName(Info.Name)
				|| OutNames.ContainsByPredicate([&Info](const FBangoEntityNameInfo& Each) { return Each.Name == Info.Name; }))
			{
				continue;
			}
			OutNames.Add(MoveTemp(Info));
		}
	}
	OutNames.Sort([](const FBangoEntityNameInfo& A, const FBangoEntityNameInfo& B) { return A.Name.LexicalLess(B.Name); });
}

void UBangoActorRegistry::GatherLevelEntityNames(const UWorld& World, TArray<FBangoLevelEntityName>& OutNames)
{
	OutNames.Reset();
	const TArray<BangoActorRegistryPrivate::FSourcedNamer> AllNamers = BangoActorRegistryPrivate::Namers().Get();
	for (TActorIterator<AActor> It(const_cast<UWorld*>(&World)); It; ++It)
	{
		const AActor* Actor = *It;
		if (!IsValid(Actor) || Actor->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
		{
			continue;
		}
		// Its Bango ID name wins, as while playing; without one, the first namer's name.
		const UBangoIDActorComponent* Component = Actor->FindComponentByClass<UBangoIDActorComponent>();
		if (Component && !Component->BangoName.IsNone())
		{
			OutNames.Add({ Component->BangoName.Name, Actor, NAME_None });
			continue;
		}
		for (const BangoActorRegistryPrivate::FSourcedNamer& Each : AllNamers)
		{
			const FName Name = Each.Namer(*Actor);
			if (BangoActorRegistryPrivate::IsPluginName(Name))
			{
				OutNames.Add({ Name, Actor, Each.Source });
				break;
			}
		}
	}
}

FName UBangoActorRegistry::NameByPlugins(const AActor& Actor, FName& OutSource) const
{
	for (const BangoActorRegistryPrivate::FSourcedNamer& Each : BangoActorRegistryPrivate::Namers().Get())
	{
		const FName Name = Each.Namer(Actor);
		if (Name.IsNone())
		{
			continue;
		}
		if (!BangoActorRegistryPrivate::IsPluginName(Name))
		{
			UE_LOG(LogBango, Warning, TEXT("An entity namer named actor '%s' '%s', which a script can't write after '@': ignored."), *Actor.GetActorNameOrLabel(), *Name.ToString());
			continue;
		}
		if (IsTakenByAnother(Name, &Actor))
		{
			continue; // another actor has it (a Bango ID name, or another plugin's): @Name is that actor
		}
		OutSource = Each.Source;
		return Name;
	}
	return NAME_None;
}

FString UBangoActorRegistry::DescribeSource(FName Name) const
{
	const FName* Source = PluginSources.Find(Name);
	return Source ? Source->ToString() : FString(TEXT("Bango ID"));
}

bool UBangoActorRegistry::Register(FName Name, AActor* Actor, FString& OutError)
{
	const FString NameText = Name.ToString();
	if (!Actor)
	{
		OutError = FString::Printf(TEXT("Can't register Bango ID '%s': no actor."), *NameText);
		return false;
	}

	const Bango::EBangoEntityIDKind Kind = Bango::GetEntityIDKind(Name);
	if (Kind != Bango::EBangoEntityIDKind::Named && Kind != Bango::EBangoEntityIDKind::Automatic)
	{
		OutError = FString::Printf(TEXT("Actor '%s' has an invalid Bango ID name '%s'. Use letters, digits and '_', not starting with a digit, at most 255 characters (scripts write it as @%s)."),
			*Actor->GetName(), *NameText, *NameText);
		return false;
	}

	if (IsTakenByAnother(Name, Actor))
	{
		const UObject* Existing = Objects.Find(Name)->Get();
		OutError = Kind == Bango::EBangoEntityIDKind::Named
			? FString::Printf(TEXT("Actor '%s' (Bango ID) uses '%s', which is already used by '%s' (%s). Names are the same whatever their case."),
				*Actor->GetActorNameOrLabel(), *NameText, *BangoActorRegistryPrivate::GetObjectDisplayName(Existing), *DescribeSource(Name))
			: FString::Printf(TEXT("Actor '%s' has the same automatic Bango ID as '%s' (was one copied from the other?), so it isn't registered."),
				*Actor->GetName(), *Existing->GetName());
		return false;
	}

	PluginSources.Remove(Name); // a plugin's name for this same actor: it's its Bango ID name now
	Add(Name, Actor);
	return true;
}

bool UBangoActorRegistry::RegisterPluginName(FName Name, AActor* Actor, FName Source, FString& OutError)
{
	const FString NameText = Name.ToString();
	if (!Actor || Source.IsNone())
	{
		OutError = FString::Printf(TEXT("Can't register the name '%s': %s."), *NameText, Actor ? TEXT("no source given") : TEXT("no actor"));
		return false;
	}
	if (!BangoActorRegistryPrivate::IsPluginName(Name))
	{
		OutError = FString::Printf(TEXT("Actor '%s' (%s) can't be named '%s': a script couldn't write it after '@'. Use letters, digits and '_', not starting with a digit, at most 255 characters."),
			*Actor->GetActorNameOrLabel(), *Source.ToString(), *NameText);
		return false;
	}
	if (IsTakenByAnother(Name, Actor))
	{
		OutError = FString::Printf(TEXT("Actor '%s' (%s) uses '%s', which is already used by '%s' (%s). Names are the same whatever their case."),
			*Actor->GetActorNameOrLabel(), *Source.ToString(), *NameText,
			*BangoActorRegistryPrivate::GetObjectDisplayName(Objects.Find(Name)->Get()), *DescribeSource(Name));
		return false;
	}
	if (const TWeakObjectPtr<UObject>* Existing = Objects.Find(Name); Existing && Existing->Get() == Actor && !PluginSources.Contains(Name))
	{
		return true; // already its Bango ID name: left as it is
	}
	PluginSources.Add(Name, Source);
	Add(Name, Actor);
	return true;
}

void UBangoActorRegistry::UnregisterPluginName(FName Name, const AActor* Actor, FName Source)
{
	const FName* Registered = PluginSources.Find(Name);
	if (Registered && *Registered == Source)
	{
		Unregister(Name, Actor);
	}
}

void UBangoActorRegistry::Add(FName Name, UObject* Object) const
{
	++Version;
	Objects.Add(Name, Object);
	Bango::SetEntityDisplayName(Name, BangoActorRegistryPrivate::GetObjectDisplayName(Object));

	// Which of an object's names is its entity name: a Bango ID name, else a plugin's name, else any other ID.
	auto GetRank = [this](FName Each)
	{
		return Bango::GetEntityIDKind(Each) != Bango::EBangoEntityIDKind::Named ? 0 : PluginSources.Contains(Each) ? 1 : 2;
	};
	FName& EntityID = EntityIDs.FindOrAdd(Object);
	const bool bHasOne = !EntityID.IsNone() && EntityID != Name && Objects.Contains(EntityID);
	if (!bHasOne)
	{
		EntityID = Name;
	}
	else if (GetRank(Name) > GetRank(EntityID))
	{
		// It was an entity by another ID before it got this name: the old one still finds it, but this is used from now on.
		const FString NameText = Name.ToString();
		Bango::ReportError(FString::Printf(TEXT("Actor '%s' was given the name '%s' (%s) after scripts had already used it as '%s'. Both find it, but scripts may hold the old one, which isn't equal to @%s."),
			*BangoActorRegistryPrivate::GetObjectDisplayName(Object), *NameText, *DescribeSource(Name), *EntityID.ToString(), *NameText));
		EntityID = Name;
	}
}

void UBangoActorRegistry::Remove(FName Name)
{
	Objects.Remove(Name);
	PluginSources.Remove(Name);
}

void UBangoActorRegistry::Unregister(FName Name, const UObject* Object)
{
	++Version;
	if (const TWeakObjectPtr<UObject>* Existing = Objects.Find(Name))
	{
		// Also removes stale entries whose object is already gone.
		if (!Existing->IsValid() || Existing->Get() == Object)
		{
			Remove(Name);
		}
	}
	if (const FName* EntityID = EntityIDs.Find(Object); EntityID && *EntityID == Name)
	{
		EntityIDs.Remove(Object);
	}
}

UObject* UBangoActorRegistry::FindEntity(FName Name) const
{
	if (Name.IsNone())
	{
		return nullptr;
	}
	if (Name == Bango::GetPlayerEntityName())
	{
		return GetPlayerPawn();
	}
	if (const TWeakObjectPtr<UObject>* Found = Objects.Find(Name))
	{
		if (UObject* Object = Found->Get())
		{
			return Object;
		}
	}

	// Not registered. A Level ID from before (a saved script, or one made in an earlier play): find it by its path.
	const FString Path = Bango::GetLevelEntityPath(Name);
	if (!Path.IsEmpty())
	{
		AActor* Actor = FindLevelActor(Path);
		if (Actor)
		{
			Add(Name, Actor);
		}
		return Actor;
	}

	// A Component ID: its actor, then the component of that name on it.
	FName OwnerID;
	FString ComponentName;
	if (!Bango::SplitComponentEntityID(Name, OwnerID, ComponentName))
	{
		return nullptr;
	}
	AActor* Owner = Cast<AActor>(FindEntity(OwnerID));
	if (!Owner)
	{
		return nullptr;
	}
	for (UActorComponent* Component : Owner->GetComponents())
	{
		if (IsValid(Component) && Component->GetName().Equals(ComponentName, ESearchCase::IgnoreCase))
		{
			// Remembered, except on the player's pawn (`player` can be another pawn later).
			if (Bango::GetEntityIDKind(OwnerID) != Bango::EBangoEntityIDKind::Keyword)
			{
				Add(Name, Component);
			}
			return Component;
		}
	}
	return nullptr;
}

AActor* UBangoActorRegistry::FindActor(FName Name) const
{
	return Cast<AActor>(FindEntity(Name));
}

AActor* UBangoActorRegistry::FindLevelActor(const FString& Path) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	// The path is kept without Play in Editor's prefix (UEDPIE_0_ on its package's name): put this world's back.
	FString WorldPath = Path;
	if (World->IsPlayInEditor())
	{
		int32 Dot = INDEX_NONE;
		if (Path.FindChar(TEXT('.'), Dot))
		{
			WorldPath = UWorld::ConvertToPIEPackageName(Path.Left(Dot), World->GetOutermost()->GetPIEInstanceID()) + Path.Mid(Dot);
		}
	}
	AActor* Actor = FindObject<AActor>(nullptr, *WorldPath);
	return IsValid(Actor) && Actor->GetWorld() == World ? Actor : nullptr;
}

FName UBangoActorRegistry::GetOrMakeEntityID(const UObject* Object, FString& OutError)
{
	if (!Object)
	{
		OutError = TEXT("There's nothing there (null).");
		return NAME_None;
	}
	if (const AActor* Actor = Cast<AActor>(Object))
	{
		return GetOrMakeActorID(Actor, OutError);
	}
	if (const UActorComponent* Component = Cast<UActorComponent>(Object))
	{
		return GetOrMakeComponentID(Component, OutError);
	}
	OutError = FString::Printf(TEXT("'%s' is a %s: only actors and actor components can be entities."), *Object->GetName(), *Object->GetClass()->GetName());
	return NAME_None;
}

FName UBangoActorRegistry::GetOrMakeActorID(const AActor* Actor, FString& OutError)
{
	if (Actor->GetWorld() != GetWorld())
	{
		OutError = FString::Printf(TEXT("Actor '%s' isn't in this game world."), *Actor->GetActorNameOrLabel());
		return NAME_None;
	}
	AActor* MutableActor = const_cast<AActor*>(Actor);

	// A Bango ID component that hasn't registered yet (its actor hasn't begun play): now.
	UBangoIDActorComponent* Component = MutableActor->FindComponentByClass<UBangoIDActorComponent>();
	if (Component && !Component->IsRegistered())
	{
		Component->RegisterName();
	}

	const FName* Known = EntityIDs.Find(Actor);
	const bool bKnown = Known && !Known->IsNone() && Objects.Contains(*Known);
	if (bKnown && Bango::GetEntityIDKind(*Known) == Bango::EBangoEntityIDKind::Named)
	{
		return *Known;
	}
	if (Component && !Component->BangoName.IsNone() && !Component->IsRegistered())
	{
		OutError = FString::Printf(TEXT("Actor '%s' has a Bango ID component, but its name '%s' isn't registered (it may be invalid or used by another actor)."),
			*Actor->GetActorNameOrLabel(), *Component->BangoName.Name.ToString());
		return NAME_None;
	}
	// A name a plugin registered for it was found above. Else a namer's name for it (a dialogue system's character),
	// registered now for the rest of the play, as RegisterPluginName would: before `player`.
	FName Source;
	if (const FName PluginName = NameByPlugins(*Actor, Source); !PluginName.IsNone())
	{
		PluginSources.Add(PluginName, Source);
		Add(PluginName, MutableActor);
		return PluginName;
	}
	if (GetPlayerPawn() == Actor)
	{
		return Bango::GetPlayerEntityName(); // the player's pawn needs no Bango ID: it's the `player` entity
	}
	if (bKnown)
	{
		return *Known;
	}

	// Placed in a level: its path there, which is the same each time the level is played.
	if (Actor->bNetStartup || Actor->HasAnyFlags(RF_WasLoaded)) // bNetStartup: there when its level started (a copy, in Play in Editor)
	{
		const FName ID = Bango::MakeLevelEntityID(UWorld::RemovePIEPrefix(Actor->GetPathName()));
		Add(ID, MutableActor);
		return ID;
	}

	// Spawned while playing: a new Automatic ID, kept on a Bango ID component (the one it has, or a new one).
	if (!Component)
	{
		Component = NewObject<UBangoIDActorComponent>(MutableActor);
		MutableActor->AddInstanceComponent(Component);
		Component->AutomaticID = Bango::MakeAutomaticEntityID(FGuid::NewGuid().ToString(EGuidFormats::Digits));
		Component->RegisterComponent(); // begins play, and registers, if its actor already has
	}
	else if (Component->AutomaticID.IsNone())
	{
		Component->AutomaticID = Bango::MakeAutomaticEntityID(FGuid::NewGuid().ToString(EGuidFormats::Digits));
	}
	Component->RegisterName();
	if (const FName* Made = EntityIDs.Find(Actor); Made && Objects.Contains(*Made))
	{
		return *Made;
	}
	OutError = FString::Printf(TEXT("Actor '%s' couldn't be given an automatic Bango ID."), *Actor->GetActorNameOrLabel());
	return NAME_None;
}

FName UBangoActorRegistry::GetOrMakeComponentID(const UActorComponent* Component, FString& OutError)
{
	const AActor* Owner = Component->GetOwner();
	if (!Owner)
	{
		OutError = FString::Printf(TEXT("Component '%s' isn't on an actor."), *Component->GetName());
		return NAME_None;
	}
	if (Owner->GetWorld() != GetWorld())
	{
		OutError = FString::Printf(TEXT("Component '%s' isn't in this game world."), *BangoActorRegistryPrivate::GetObjectDisplayName(Component));
		return NAME_None;
	}
	UActorComponent* MutableComponent = const_cast<UActorComponent*>(Component);

	const FName* Known = EntityIDs.Find(Component);
	if (Known && !Known->IsNone() && Objects.Contains(*Known))
	{
		return *Known;
	}

	// One that keeps its own ID: that one, once it has one.
	IBangoEntity* Keeper = Cast<IBangoEntity>(MutableComponent);
	if (Keeper)
	{
		const FName Kept = Keeper->GetBangoEntityID();
		if (!Kept.IsNone())
		{
			if (Bango::GetEntityIDKind(Kept) != Bango::EBangoEntityIDKind::Automatic)
			{
				OutError = FString::Printf(TEXT("Component '%s' keeps the entity ID '%s', which isn't an automatic one Bango made (it should only keep what SetBangoEntityID gives it)."),
					*BangoActorRegistryPrivate::GetObjectDisplayName(Component), *Kept.ToString());
				return NAME_None;
			}
			if (IsTakenByAnother(Kept, Component))
			{
				OutError = FString::Printf(TEXT("Component '%s' keeps the same entity ID as '%s' (was one copied from the other?), so it isn't registered."),
					*BangoActorRegistryPrivate::GetObjectDisplayName(Component), *BangoActorRegistryPrivate::GetObjectDisplayName(Objects.Find(Kept)->Get()));
				return NAME_None;
			}
			Add(Kept, MutableComponent);
			return Kept;
		}
	}

	// Made by its actor's class, Blueprint or level, so its name is the same each time: its actor's ID and its name.
	// (The engine's own test for referring to a component by its name over the network; a startup component is one on
	// an actor that was there when its level started, a copy of it in Play in Editor.)
	if (Component->IsNameStableForNetworking() || Component->IsNetStartupComponent())
	{
		const FName OwnerID = GetOrMakeActorID(Owner, OutError);
		if (OwnerID.IsNone())
		{
			return NAME_None;
		}
		const FName ID = Bango::MakeComponentEntityID(OwnerID, Component->GetName());
		// Not remembered on the player's pawn (as in FindEntity).
		if (Bango::GetEntityIDKind(OwnerID) != Bango::EBangoEntityIDKind::Keyword)
		{
			Add(ID, MutableComponent);
		}
		return ID;
	}

	// Added while playing: a new Automatic ID, kept on it if it can keep one.
	const FName ID = Bango::MakeAutomaticEntityID(FGuid::NewGuid().ToString(EGuidFormats::Digits));
	if (Keeper)
	{
		Keeper->SetBangoEntityID(ID);
	}
	Add(ID, MutableComponent);
	return ID;
}

APawn* UBangoActorRegistry::GetPlayerPawn() const
{
	UWorld* World = GetWorld();
	const APlayerController* Controller = World && GEngine ? GEngine->GetFirstLocalPlayerController(World) : nullptr;
	return Controller ? Controller->GetPawn() : nullptr;
}

namespace Bango
{
	bool ObjectToEntity(const UObject* Object, FBangoValue& OutValue, FString& OutError)
	{
		if (!Object)
		{
			OutValue = FBangoValue::MakeNil(FBangoType::Entity());
			return true;
		}
		UBangoActorRegistry* Registry = UBangoActorRegistry::Get(Object);
		if (!Registry)
		{
			OutError = FString::Printf(TEXT("'%s' isn't in a game world, so it can't be passed to a script as an entity."), *Object->GetName());
			return false;
		}
		const FName ID = Registry->GetOrMakeEntityID(Object, OutError);
		if (ID.IsNone())
		{
			return false;
		}
		OutValue = FBangoValue::MakeEntity(ID);
		return true;
	}

	bool ActorToEntity(const AActor* Actor, FBangoValue& OutValue, FString& OutError)
	{
		return ObjectToEntity(Actor, OutValue, OutError);
	}

	void RegisterEntity(const UObject* Object)
	{
		UBangoActorRegistry* Registry = Object ? UBangoActorRegistry::Get(Object) : nullptr;
		if (!Registry)
		{
			return;
		}
		FString Error;
		if (Registry->GetOrMakeEntityID(Object, Error).IsNone())
		{
			Bango::ReportError(Error);
		}
	}
}

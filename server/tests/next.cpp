#define main legacyTestRunner
#include "tests.cpp"
#undef main
int main(){
 std::string error;
 auto db=LoadChampionDatabaseFromFile(sample::ProductionDataPath(),&error);
 auto items=LoadItemDatabaseFromFile(sample::ProductionItemsPath(),&error);
 if(!db||!items){std::puts(error.c_str());return 1;}
 CHECK(items->All().size()==63);
 std::set<ItemId> results;
 auto simple=ChampionDatabase::Create({Def(101,"A",1)},&error);
 for(ItemId i=1;i<=8;++i) for(ItemId j=1;j<=8;++j){
    auto result=items->FindCombination(i,j);
    CHECK(result && result==items->FindCombination(j,i));
    if(!result) continue;
    results.insert(result->id);
    auto match=PlanningMatch(*simple,items.get());
    auto player=match->PlayersMutable().Get(0);
    CHECK(player->AddItemToBag(i));
    CHECK(match->TryCombineItems(0,i,j)==ActionResult::InvalidItem);
    CHECK(player->AddItemToBag(j));
    CHECK(match->TryCombineItems(0,i,j)==ActionResult::Ok);
    CHECK(player->ItemBag()==std::vector<ItemId>{result->id});
    CHECK(match->TryCombineItems(0,i,j)==ActionResult::InvalidItem);
    CHECK(player->ItemBag().size()==1);
 }
 CHECK(results.size()==36);
 CHECK(!items->FindCombination(9,51));
 CombatConfig combat;
 for(ItemId id : {34u,60u,61u,62u,63u,64u,65u,66u,67u}){
    Duel d;
    d.Add(Fighter(1,5000,0,35),1,0,{3,3});
    d.Add(Fighter(2,5000,0,40),2,1,{3,4});
    d.Finish();
    d.specs[0].items={items->Find(id)};
    auto fight=CombatSimulator(combat,nullptr,items.get()).RunFight(d.specs,180);
    CheckValid(fight,d,180,combat);
    if(id==67||id==62) CHECK(!Events(fight.log,CombatEventType::Heal,1).empty());
 }
 TestGameConfig cfg;
 std::set<int> tiers;
 for(int seed=1;seed<=100;++seed){
    SharedChampionPool pool(*db,cfg.pool);
    PlayerState p(0,cfg.player,cfg.shop,pool,seed);
    p.AddGold(100);p.AddXp(seed%2 ? 999:0);
    CHECK(p.Shop().TryReroll()==ActionResult::Ok);
    for(int i=0;i<5;++i){
      const auto* c=p.Shop().Slots()[i];CHECK(c);if(!c)continue;
      int before=p.Gold(),price=c->Price();tiers.insert(price);
      CHECK(p.Shop().TryBuy(i)==ActionResult::Ok);
      CHECK(before-p.Gold()==price);
    }
 }
 CHECK(tiers.size()==5);
 std::printf("%d checks, %d failures. %zu recipes, %zu shop tiers.\n",g_checks,g_failures,results.size(),tiers.size());
 return g_failures?1:0;
}

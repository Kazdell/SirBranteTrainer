using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Linq;
using System.Text.Json;
using LauncherUI.Models;

namespace LauncherUI.ViewModels
{
    public class MainViewModel : BindableBase
    {
        public ObservableCollection<StatGroup> LeftGroups { get; } = new();
        public ObservableCollection<StatGroup> RightGroups { get; } = new();
        private readonly Dictionary<string, StatItem> _statLookup = new();

        public MainViewModel()
        {
            InitializeData();
        }

        private void InitializeData()
        {
            var groups = new[]
            {
                new StatGroup { Title = "CORE STATS", Items = new[]
                {
                    new StatItem { Id = "willpower", Name = "Willpower", CheatId = "freeze_willpower" },
                    new StatItem { Id = "deaths", Name = "Deaths", CheatId = "freeze_deaths" }
                }},
                new StatGroup { Title = "HOUSE OF BRANTE", Items = new[]
                {
                    new StatItem { Id = "house_wealth", Name = "House Wealth", CheatId = "freeze_house_wealth" },
                    new StatItem { Id = "house_rep", Name = "House Reputation", CheatId = "freeze_house_rep" },
                    new StatItem { Id = "house_unity", Name = "House Unity", CheatId = "freeze_house_unity" }
                }},
                new StatGroup { Title = "EARLY LIFE", Items = new[]
                {
                    new StatItem { Id = "perception", Name = "Perception/Curiosity", HasFreeze = false },
                    new StatItem { Id = "determination", Name = "Determination/Activity", HasFreeze = false },
                    new StatItem { Id = "nobility", Name = "Nobility/Discipline", HasFreeze = false },
                    new StatItem { Id = "ingenuity", Name = "Ingenuity/Cunning", HasFreeze = false },
                    new StatItem { Id = "spirituality", Name = "Spirituality", HasFreeze = false }
                }},
                new StatGroup { Title = "ADULT PERSONALITY", Items = new[]
                {
                    new StatItem { Id = "diplomacy", Name = "Diplomacy", HasFreeze = false },
                    new StatItem { Id = "valor", Name = "Valor", HasFreeze = false },
                    new StatItem { Id = "theology", Name = "Theology", HasFreeze = false },
                    new StatItem { Id = "eloquence", Name = "Eloquence/Preaching", HasFreeze = false },
                    new StatItem { Id = "manipulation", Name = "Manipulation", HasFreeze = false },
                    new StatItem { Id = "scheming", Name = "Scheming/Sabotage", HasFreeze = false }
                }},
                new StatGroup { Title = "PATH / OCCUPATION", Items = new[]
                {
                    new StatItem { Id = "career", Name = "Career (Noble)", HasFreeze = false },
                    new StatItem { Id = "justice", Name = "Justice (Noble)", HasFreeze = false },
                    new StatItem { Id = "inquisition", Name = "Inquisition (Priest)", HasFreeze = false },
                    new StatItem { Id = "tolerance", Name = "Tolerance (Priest)", HasFreeze = false },
                    new StatItem { Id = "unrest", Name = "Unrest (Lotless)", HasFreeze = false },
                    new StatItem { Id = "spy_network", Name = "Spy Network (Lotless)", HasFreeze = false }
                }},
                new StatGroup { Title = "PROVINCE", Items = new[]
                {
                    new StatItem { Id = "prov_power", Name = "State Power", HasFreeze = false },
                    new StatItem { Id = "prov_church", Name = "Church Power", HasFreeze = false },
                    new StatItem { Id = "prov_wealth", Name = "Wealth of Magra", HasFreeze = false },
                    new StatItem { Id = "prov_order", Name = "Province Order", HasFreeze = false }
                }},
                new StatGroup { Title = "THE REVOLT (CH 6)", Items = new[]
                {
                    new StatItem { Id = "revolt", Name = "The Revolt", HasFreeze = false },
                    new StatItem { Id = "troops", Name = "Troops", HasFreeze = false },
                    new StatItem { Id = "nobles", Name = "Nobles", HasFreeze = false },
                    new StatItem { Id = "clergy", Name = "Clergy", HasFreeze = false },
                    new StatItem { Id = "common_folk", Name = "Common Folk", HasFreeze = false }
                }},
                new StatGroup { Title = "TAGS / SECRET PLOTS", Items = new[]
                {
                    new StatItem { Id = "heir", Name = "Heir", HasFreeze = false },
                    new StatItem { Id = "plot_brother", Name = "Conspiracy Brother", HasFreeze = false },
                    new StatItem { Id = "plot_sister", Name = "Conspiracy Sister", HasFreeze = false }
                }}
            };

            bool isLeft = true;
            foreach (var g in groups)
            {
                if (isLeft) LeftGroups.Add(g);
                else RightGroups.Add(g);
                isLeft = !isLeft;

                foreach (var item in g.Items)
                {
                    _statLookup[item.Id] = item;
                }
            }
        }

        public void UpdateStatsFromJson(string jsonString)
        {
            try
            {
                using var doc = JsonDocument.Parse(jsonString);
                var root = doc.RootElement;
                if (!root.TryGetProperty("action", out var actProp) || actProp.GetString() != "stats_update")
                    return;

                foreach (var prop in root.EnumerateObject())
                {
                    if (prop.Name == "action" || prop.Name == "relation") continue; // Relation is handled separately in UI for now

                    if (_statLookup.TryGetValue(prop.Name, out var statItem))
                    {
                        var valStr = prop.Value.GetInt32().ToString();
                        statItem.ValueString = valStr;
                    }
                }
            }
            catch (JsonException)
            {
                // Ignore parsing errors for partial/malformed JSON
            }
        }
    }
}

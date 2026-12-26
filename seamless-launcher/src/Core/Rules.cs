using System;
using System.Collections.Generic;
using System.Linq;

namespace SeamlessLauncher;

/// <summary>Les modes de coopération proposés. Un mode n'apparaît ici que si le jeu applique vraiment ses règles.</summary>
public enum CoopMode { Seamless, Survival, Free, Custom }

/// <summary>
/// Les règles d'une aventure. L'hôte les choisit, elles sont gardées avec l'aventure ; les invités les reçoivent, personne n'a à
/// les recopier. Le mode n'est pas enregistré : il se déduit des règles, donc le nom affiché ne peut pas mentir.
/// </summary>
public sealed class Rules
{
    /// <summary>L'histoire, les quêtes, les sanctuaires et les coffres valent pour tout le groupe ; faux : chacun avance de son côté.</summary>
    public bool Progress = true;
    /// <summary>Les cinématiques se jouent chez tous les joueurs proches.</summary>
    public bool Scenes = true;
    /// <summary>Un seul exemplaire de chaque butin pour tout le groupe ; faux : chacun reçoit le sien.</summary>
    public bool SharedLoot;
    public bool PlayerDamage;
    public bool FightInvites = true, BloodMoon = true, StoryVoices = true;
    /// <summary>Difficulté fixée à la création de l'aventure ; null si on ne la connaît pas (aventure ou hôte d'une version précédente).</summary>
    public bool? Expert;

    // L'ordre est celui du réseau et des fichiers : on ajoute à la fin, on ne déplace rien.
    bool[] Bits => new[] { SharedLoot, FightInvites, BloodMoon, StoryVoices, Scenes, PlayerDamage, Progress };
    public string Pack() => string.Concat(Bits.Select(b => b ? '1' : '0')) + (Expert == null ? "" : Expert == true ? "1" : "0");

    public static Rules Unpack(string s)
    {
        var r = new Rules();
        if (s == null || s.Length < 4 || s.Any(c => c != '0' && c != '1')) return r;
        r.SharedLoot = s[0] == '1'; r.FightInvites = s[1] == '1'; r.BloodMoon = s[2] == '1'; r.StoryVoices = s[3] == '1';
        if (s.Length >= 6) { r.Scenes = s[4] == '1'; r.PlayerDamage = s[5] == '1'; }
        if (s.Length >= 7) r.Progress = s[6] == '1';
        if (s.Length >= 8) r.Expert = s[7] == '1';
        if (!r.Progress) r.SharedLoot = false;   // (un butin unique n'a pas de sens quand chacun a ses coffres)
        return r;
    }

    /// <summary>Les règles des versions précédentes, communes à toutes les aventures : reprises par celles qui n'en ont pas encore.</summary>
    public static Rules Of(LauncherSettings s)
    {
        var game = new GameSettings(s);
        bool On(string key) => game.Get(GameOption.All.First(o => o.Key == key)) == "1";
        return new() { SharedLoot = s.SharedLoot, FightInvites = s.FightInvites, BloodMoon = s.BloodMoon, StoryVoices = s.StoryVoices, Scenes = On("coop_shared_story"), PlayerDamage = On("coop_player_damage") };
    }

    public static Rules For(CoopMode m) => m == CoopMode.Free ? new() { Progress = false, Scenes = false, StoryVoices = false } : new() { SharedLoot = m == CoopMode.Survival };

    /// <summary>Les dégâts entre joueurs sont un réglage à part : ils ne changent pas le mode.</summary>
    public CoopMode Mode => !Progress ? (!Scenes && !StoryVoices && FightInvites && BloodMoon ? CoopMode.Free : CoopMode.Custom)
        : !Scenes || !FightInvites || !BloodMoon || !StoryVoices ? CoopMode.Custom : SharedLoot ? CoopMode.Survival : CoopMode.Seamless;

    public static string NameOf(CoopMode m) => m switch { CoopMode.Seamless => "Seamless", CoopMode.Survival => "Survie coopérative", CoopMode.Free => "Coopération libre", _ => "Personnalisé" };

    public static string Pitch(CoopMode m) => m switch
    {
        CoopMode.Seamless => "Vivez toute l'aventure ensemble dans un Hyrule partagé, avec chacun son équipement, son inventaire et ses récompenses.",
        CoopMode.Survival => "Une aventure plus exigeante : chaque butin n'existe qu'une fois, à vous de le répartir.",
        CoopMode.Free => "Le même monde et les mêmes ennemis, mais chacun avance dans sa propre histoire, à son rythme.",
        _ => "Vos propres règles, choisies dans les réglages avancés.",
    };

    /// <summary>Ce que le jeu fera, règle par règle. Les textes dépendent des règles elles-mêmes, jamais du nom du mode.</summary>
    public List<(string Title, string Text)> Describe() => (Expert == null ? new List<(string, string)>() : new() { ("Difficulté", Expert == true ? "Expert, pour tous les joueurs. Les deux DLC sont nécessaires chez chacun." : "Normale, pour tous les joueurs.") }).Concat(new List<(string, string)>
    {
        ("Histoire", Progress ? "Commune : chaque étape compte pour tous, même absents." : "Chacun la sienne : quêtes, sanctuaires, tours."),
        ("Cinématiques", Scenes ? "Jouées ensemble quand vous êtes proches." : "Chacun les siennes."),
        ("Dialogues importants", Scenes ? "Ils attendent l'accord de tous avant de commencer." : "Chacun les siens, sans attendre."),
        ("Ennemis", "Les mêmes pour tous, avec une vie commune."),
        ("Coffres", !Progress ? "Chacun les siens : ouvert chez l'un, il reste fermé chez l'autre." : SharedLoot ? "Communs, un seul contenu : il va à celui qui ouvre." : "Communs : chacun reçoit le contenu, sur place ou plus tard."),
        ("Butin", SharedLoot ? "Un seul exemplaire, au premier qui le ramasse. Prévu pour deux joueurs." : "Chacun le sien."),
        ("Objets de quête", Progress ? "Toujours donnés à tous : orbes, paravoile, objets clés." : "Chacun les siens."),
        ("Inventaires", "Chacun le sien, avec ses cœurs et son endurance."),
        ("Combats de boss", FightInvites ? "Les joueurs éloignés reçoivent une invitation." : "Pas d'invitation : venez à pied."),
        ("Lune de sang", BloodMoon ? "Commune, au même moment." : "Chacun la sienne."),
        ("Voix de Zelda", StoryVoices ? "Entendue par tous, où que vous soyez." : "Seulement chez celui qui la déclenche."),
        ("Dégâts entre joueurs", PlayerDamage ? "Activés : attention à vos coups." : "Désactivés."),
    }).ToList();
}

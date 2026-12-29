using System;
using System.IO;

namespace SeamlessLauncher;

/// <summary>Un jeu resté ouvert (lanceur fermé brutalement) : un message clair, rien n'est touché.</summary>
static class OpenGameTests
{
    public static void Run(Action<string, bool> check, string root)
    {
        var dir = Path.Combine(root, "jeu ouvert");
        var game = new GameInstall(dir);
        Directory.CreateDirectory(game.SaveDir);
        File.WriteAllText(Path.Combine(game.SaveDir, "game_data.sav"), "partie");
        var held = Path.Combine(game.PlayDir, "savagewind.log");
        File.WriteAllText(held, "journal");

        var stamp = Path.Combine(game.ModDir, "local", "overlay", "coop_mods_stamp.txt");
        Directory.CreateDirectory(Path.GetDirectoryName(stamp));
        bool before = game.ModsActive;
        File.WriteAllText(stamp, "none\r\n");
        bool none = game.ModsActive;
        File.WriteAllText(stamp, "12-0123456789abcdef\r\n");
        check("mods : signalés seulement quand la préparation en a mis", !before && !none && game.ModsActive);

        bool Refused(Action a)
        {
            try { a(); return false; }
            catch (UserError e) { return e.Message == GameInstall.AlreadyOpen; }
        }

        Exception raw = null, denied = new UnauthorizedAccessException("refusé");
        using (new FileStream(held, FileMode.Open, FileAccess.Write, FileShare.None))
            try { File.ReadAllText(held); } catch (IOException e) { raw = e; }
        check("fichier tenu : erreur brute obtenue", raw != null);
        check("fichier tenu sans jeu : autre programme désigné", GameInstall.Explain(raw)?.Contains("autre programme") == true);
        check("fichier tenu : erreur emballée reconnue", GameInstall.Explain(new AggregateException(raw)) != null);
        check("accès refusé sans jeu : laissé tel quel", GameInstall.Explain(denied) == null);
        check("autre erreur : laissée telle quelle", GameInstall.Explain(new IOException("disque plein")) == null && GameInstall.Explain(new UserError("x", raw)) == null);

        bool open = true;
        GameInstall.RunningProbe = () => open;
        try
        {
            check("jeu ouvert : fichier tenu dit en clair", GameInstall.Explain(raw) == GameInstall.AlreadyOpen && GameInstall.Explain(denied) == GameInstall.AlreadyOpen);
            check("jeu ouvert : pas de lancement", Refused(() => GameRunner.Start(game, null)));
            check("jeu ouvert : pas de préparation", Refused(() => GameRunner.PrepareAsync(game, (_, _) => { }, default).GetAwaiter().GetResult()));
            check("jeu ouvert : pas de copie du profil", Refused(() => Backups.Create(game, "essai")));
            check("jeu ouvert : journal intact", File.ReadAllText(held) == "journal" && !File.Exists(Path.Combine(game.PlayDir, "savagewind.prev.log")));
            open = false;
            check("jeu fermé : la copie du profil repart", Backups.Create(game, "essai") != null);
        }
        finally { GameInstall.RunningProbe = null; }
    }
}
using System;

namespace Kontakts.NanoP02
{
    internal static class Program
    {
        [STAThread]
        private static void Main()
        {
            NightApp.SelfTest();
            NightApp.Run(AppDomain.CurrentDomain.BaseDirectory);
        }
    }
}

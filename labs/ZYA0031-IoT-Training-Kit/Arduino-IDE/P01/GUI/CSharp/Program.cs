using System;

namespace Kontakts.NanoP01
{
    internal static class Program
    {
        [STAThread]
        private static void Main()
        {
            TrafficApp.SelfTest();
            TrafficApp.Run(AppDomain.CurrentDomain.BaseDirectory);
        }
    }
}
